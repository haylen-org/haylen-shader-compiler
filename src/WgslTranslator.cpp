#include "WgslTranslator.hpp"

#include <optional>
#include <span>
#include <vector>

#include <src/tint/api/tint.h>
#include <src/tint/lang/core/ir/builder.h>
#include <src/tint/lang/core/ir/core_builtin_call.h>
#include <src/tint/lang/core/ir/load.h>
#include <src/tint/lang/core/ir/module.h>
#include <src/tint/lang/core/ir/var.h>
#include <src/tint/lang/spirv/reader/reader.h>
#include <src/tint/lang/wgsl/inspector/inspector.h>
#include <src/tint/lang/wgsl/program/program.h>
#include <src/tint/lang/wgsl/writer/writer.h>

#include "SpirvPatcher.hpp"
#include "TargetBindings.hpp"

namespace haylen::shaderc {

void WgslTranslator::initializeProcess() {
    tint::Initialize();
}

void WgslTranslator::bind(Package::Code& code) {
    TargetBindings::assignSets(code);
}

std::string WgslTranslator::translate(const Translation::Stage& stage, const Package::Code& view, Package::Function& function, const ShaderSource& source) {
    const ShaderSource::Stage& written = source.stages[stage.stage];

    // WebGPU binds a texture of the sample type "depth" only to a depth texture of WGSL, also where no sampler compares it.
    std::vector<SpirvPatcher::Binding> depthBindings;
    for (const Package::Texture& texture : view.layout->textures) {
        if (texture.sampleType == Package::SampleType::Depth) {
            const Package::Binding& binding = view.textures.at(texture.slot);
            depthBindings.push_back({.set = static_cast<std::uint32_t>(binding.set), .binding = static_cast<std::uint32_t>(binding.binding)});
        }
    }

    const std::vector<std::uint32_t> refined = SpirvPatcher::markDepthImages(SpirvPatcher::refineDerivatives(TargetBindings::rebind(*stage.words, view)), depthBindings);
    tint::Result<tint::core::ir::Module> module = tint::spirv::reader::ReadIR(SpirvPatcher::fetchMultisampledImages(refined));
    if (module != tint::Success) {
        throw Translation::fail(source, written, view.target, "Tint", module.Failure().reason);
    }
    makeFramesExternal(module.Get(), view);

    // Derivatives and subgroup functions keep the rules of GLSL, which allow them in control flow that differs between invocations, and a stage that requires subgroups enables them, which a WebGPU device with the feature runs.
    tint::wgsl::writer::Options options;
    options.allow_non_uniform_derivatives = true;
    options.allow_non_uniform_subgroup_operations = true;
    if ((stage.requirements & Package::requirementBit(Package::Requirement::Subgroups)) != 0) {
        options.allowed_features.extensions.insert(tint::wgsl::Extension::kSubgroups);
    }
    tint::Result<tint::Program> program = tint::wgsl::writer::ProgramFromIR(module.Get(), options);
    if (program != tint::Success) {
        throw Translation::fail(source, written, view.target, "Tint", program.Failure().reason);
    }
    tint::Result<tint::wgsl::writer::Output> output = tint::wgsl::writer::Generate(program.Get(), options);
    if (output != tint::Success) {
        throw Translation::fail(source, written, view.target, "Tint", output.Failure().reason);
    }

    tint::inspector::Inspector inspector(program.Get());
    function.entry = inspector.GetEntryPoints().front().name;
    return output->wgsl;
}

// WebGPU samples an external texture at its base level and clamped to its edge, with the planes and the conversion of the frame done by the device, so the texture of a frame takes the type of an external texture and its one read, at the base level, becomes the read of one.
void WgslTranslator::makeFramesExternal(tint::core::ir::Module& module, const Package::Code& view) {
    tint::core::type::Manager& types = module.Types();
    const tint::core::type::ExternalTexture* external = types.external_texture();
    tint::core::ir::Builder builder(module);
    for (const Package::Frame& frame : view.layout->frames) {
        const Package::Binding& binding = view.textures.at(frame.texture);
        for (tint::core::ir::Instruction* instruction : *module.root_block) {
            auto* variable = instruction->As<tint::core::ir::Var>();
            const std::optional<tint::BindingPoint> point = variable == nullptr ? std::nullopt : variable->BindingPoint();
            if (!point || point->group != static_cast<std::uint32_t>(binding.set) || point->binding != static_cast<std::uint32_t>(binding.binding)) {
                continue;
            }
            variable->Result()->SetType(types.ptr(tint::core::AddressSpace::kHandle, external, tint::core::Access::kRead));

            std::vector<tint::core::ir::CoreBuiltinCall*> reads;
            for (const tint::core::ir::Usage& load : variable->Result()->UsagesUnsorted()) {
                tint::core::ir::InstructionResult* loaded = load.instruction->As<tint::core::ir::Load>()->Result();
                loaded->SetType(external);
                for (const tint::core::ir::Usage& read : loaded->UsagesUnsorted()) {
                    reads.push_back(read.instruction->As<tint::core::ir::CoreBuiltinCall>());
                }
            }
            for (tint::core::ir::CoreBuiltinCall* read : reads) {
                const std::span<tint::core::ir::Value* const> arguments = read->Args();
                // clang-format off
                builder.InsertBefore(read, [&builder, read, &arguments] {
                    tint::core::ir::Value* sampled = builder.Call(read->Result()->Type(), tint::core::BuiltinFn::kTextureSampleBaseClampToEdge, arguments[0], arguments[1], arguments[2]);
                    read->Result()->ReplaceAllUsesWith(sampled);
                });
                // clang-format on
                read->Destroy();
            }
        }
    }
}

} // namespace haylen::shaderc
