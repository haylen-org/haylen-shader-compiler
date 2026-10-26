#include "GlslTranslator.hpp"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include <spirv_glsl.hpp>

#include "VaryingPacker.hpp"

namespace haylen::shaderc {

Translation GlslTranslator::translate(std::string_view name, Package::Layout layout, const StageCompiler::Result& compiled, const ShaderSource& source, const ShaderSource::Program& sourceProgram, Package::Target target) {
    if (target == Package::Target::Glsl300es) {
        VaryingPacker::check(std::string(name), compiled, source, sourceProgram);
    }

    const std::uint32_t version = chooseVersion(layout, target);
    Translation translation{.code = {.target = target, .layout = std::move(layout)}};
    for (const Package::StorageBuffer& buffer : translation.code.layout.storageBuffers) {
        translation.code.storageBuffers[buffer.slot] = {.binding = buffer.slot};
    }
    translation.vertexSource = translateStage(compiled.vertex, translation.code, version, source, source.stages[sourceProgram.vertex]);
    translation.fragmentSource = translateStage(compiled.fragment, translation.code, version, source, source.stages[sourceProgram.fragment]);
    translation.code.vertex.entry = "main";
    translation.code.fragment.entry = "main";
    return translation;
}

std::uint32_t GlslTranslator::chooseVersion(const Package::Layout& layout, Package::Target target) noexcept {
    if (target == Package::Target::Glsl430) {
        return kDesktopVersion;
    }

    // Both stages of a program take the same version, since OpenGL ES links only stages of one version.
    const bool cubeArrays = std::ranges::any_of(layout.textures, [](const Package::Texture& texture) { return texture.type == Package::TextureType::CubeArray; });
    if (cubeArrays) {
        return kEmbeddedCubeArrayVersion;
    }
    const bool multisampled = std::ranges::any_of(layout.textures, [](const Package::Texture& texture) { return texture.type == Package::TextureType::Texture2DMultisample; });
    return multisampled || target == Package::Target::Glsl310es ? kEmbeddedMultisampleVersion : kEmbeddedVersion;
}

std::string GlslTranslator::translateStage(const std::vector<std::uint32_t>& words, Package::Code& code, std::uint32_t version, const ShaderSource& source, const ShaderSource::Stage& stage) {
    try {
        spirv_cross::CompilerGLSL compiler(words);
        spirv_cross::CompilerGLSL::Options options = compiler.get_common_options();
        options.version = version;
        options.es = code.target != Package::Target::Glsl430;
        options.enable_420pack_extension = false;
        options.fragment.default_float_precision = spirv_cross::CompilerGLSL::Options::Highp;
        options.fragment.default_int_precision = spirv_cross::CompilerGLSL::Options::Highp;
        compiler.set_common_options(options);

        // A renderer binds every uniform block to the binding point of its slot by the name of the block, so the blocks keep no bindings.
        const spirv_cross::ShaderResources resources = compiler.get_shader_resources();
        for (const spirv_cross::Resource& resource : resources.uniform_buffers) {
            const auto slot = static_cast<int>(compiler.get_decoration(resource.id, spv::DecorationBinding));
            code.blockNames[slot] = compiler.get_name(resource.base_type_id);
            compiler.unset_decoration(resource.id, spv::DecorationBinding);
            compiler.unset_decoration(resource.id, spv::DecorationDescriptorSet);
        }

        // Every storage buffer keeps its slot as its binding, which GLSL 4.30 and GLSL ES 3.10 bind it at.
        for (const spirv_cross::Resource& resource : resources.storage_buffers) {
            compiler.unset_decoration(resource.id, spv::DecorationDescriptorSet);
        }

        // A renderer binds every combined sampler to a texture unit of its own by name, so the samplers keep no bindings.
        compiler.build_combined_image_samplers();
        for (const spirv_cross::CombinedImageSampler& combined : compiler.get_combined_image_samplers()) {
            compiler.set_name(combined.combined_id, compiler.get_name(combined.image_id) + "_" + compiler.get_name(combined.sampler_id));
            compiler.unset_decoration(combined.combined_id, spv::DecorationBinding);
            compiler.unset_decoration(combined.combined_id, spv::DecorationDescriptorSet);
        }
        std::string text = compiler.compile();

        for (const spirv_cross::CombinedImageSampler& combined : compiler.get_combined_image_samplers()) {
            const std::string& texture = compiler.get_name(combined.image_id);
            const std::string& sampler = compiler.get_name(combined.sampler_id);
            if (compiler.get_name(combined.combined_id) != texture + "_" + sampler) {
                throw CompileError(source.diagnose(stage.location, std::format("The texture \"{}\" and the sampler \"{}\" combine into \"{}_{}\", which the GLSL targets cannot name. Rename the texture or the sampler.", texture, sampler, texture, sampler)));
            }
        }
        return text;
    } catch (const spirv_cross::CompilerError& error) {
        throw Translation::fail(source, stage, code.target, "SPIRV-Cross", error.what());
    }
}

} // namespace haylen::shaderc
