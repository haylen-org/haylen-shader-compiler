#include "Translation.hpp"

#include <algorithm>
#include <format>
#include <span>
#include <string>
#include <utility>

#include "ByteReader.hpp"
#include "ByteWriter.hpp"
#include "GlslTranslator.hpp"
#include "HlslTranslator.hpp"
#include "MetalTranslator.hpp"
#include "SpirvTranslator.hpp"
#include "WgslTranslator.hpp"
#include "haylen/shaderc/PackageWriter.hpp"

namespace haylen::shaderc {

Package::Code Translation::bind(std::shared_ptr<const Package::Layout> layout, Package::Target target) {
    Package::Code code{.target = target, .layout = std::move(layout)};
    switch (target) {
    case Package::Target::MslMacos:
    case Package::Target::MslIos:
    case Package::Target::MslIosSimulator:
        MetalTranslator::bind(code);
        break;
    case Package::Target::Hlsl5:
    case Package::Target::Dxil:
        HlslTranslator::bind(code);
        break;
    case Package::Target::Glsl430:
    case Package::Target::Glsl300es:
    case Package::Target::Glsl310es:
        GlslTranslator::bind(code);
        break;
    case Package::Target::Wgsl:
        WgslTranslator::bind(code);
        break;
    case Package::Target::Spirv:
    // The options never name the target of a port, whose code the shader tool of the port writes after the translations.
    case Package::Target::Port:
        SpirvTranslator::bind(code);
        break;
    }
    return code;
}

std::uint32_t Translation::chooseVersion(const Package::Code& code) noexcept {
    return Package::isGlsl(code.target) ? GlslTranslator::chooseVersion(*code.layout, code.target) : 0;
}

std::string Translation::translate(const Stage& stage, const Package::Code& view, std::uint32_t version, bool sourceMap, Package::Function& function, const ShaderSource& source) {
    switch (view.target) {
    case Package::Target::MslMacos:
    case Package::Target::MslIos:
    case Package::Target::MslIosSimulator:
        return MetalTranslator::translate(stage, view, function, source);
    case Package::Target::Hlsl5:
    case Package::Target::Dxil:
        return HlslTranslator::translate(stage, view, function, source);
    case Package::Target::Glsl430:
    case Package::Target::Glsl300es:
    case Package::Target::Glsl310es:
        return GlslTranslator::translate(stage, view, version, function, source);
    case Package::Target::Wgsl:
        return WgslTranslator::translate(stage, view, function, source);
    case Package::Target::Spirv:
    case Package::Target::Port:
        break;
    }
    return SpirvTranslator::translate(stage, view, sourceMap, function);
}

std::string Translation::take(const Stage& stage, const Package::Code& view, std::uint32_t version, bool sourceMap, Package::Function& function, const ShaderSource& source, const StageCache& cache) {
    // clang-format off
    const StageCache::Bytes made = cache.take(StageCache::Step::Translation, describe(stage, view, version, sourceMap), [&] {
        Package::Function translated;
        const std::string text = translate(stage, view, version, sourceMap, translated, source);
        ByteWriter result;
        result.writeString(translated.entry);
        result.writeString(translated.profile);
        result.writeBytes({reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
        return std::move(result.getBytes());
    });
    // clang-format on
    ByteReader reader(made);
    function.entry = reader.readString();
    function.profile = reader.readString();
    const std::span<const std::uint8_t> text = reader.readRest();
    return {text.begin(), text.end()};
}

std::string Translation::restoreLines(std::string text, const std::vector<SpirvLines::Place>& places, Package::Target target, const ShaderSource& source, std::size_t stage) {
    switch (target) {
    case Package::Target::MslMacos:
    case Package::Target::MslIos:
    case Package::Target::MslIosSimulator:
    case Package::Target::Hlsl5:
    case Package::Target::Dxil:
        return places.empty() ? text : SpirvLines::restore(text, places, source);
    case Package::Target::Spirv:
        return SpirvTranslator::restoreLines(text, places, source, source.stages[stage]);
    default:
        return text;
    }
}

// Everything that decides the translation of a stage. The source only names the stage in an error, which no cache keeps, and the SPIR-V tells its kind.
StageCache::Bytes Translation::describe(const Stage& stage, const Package::Code& view, std::uint32_t version, bool sourceMap) {
    ByteWriter inputs;
    inputs.writeByte(static_cast<std::uint8_t>(view.target));
    inputs.writeByte(sourceMap ? 1 : 0);
    inputs.writeWord(stage.requirements);
    inputs.writeWord(version);
    const std::vector<std::uint8_t> layout = PackageWriter::describeLayout(*view.layout);
    inputs.writeCount(layout.size(), 4);
    inputs.writeBytes(layout);
    for (const std::map<int, Package::Binding>* bindings : {&view.blocks, &view.storageBuffers, &view.textures, &view.samplers, &view.images, &view.tileInputs}) {
        inputs.writeCount(bindings->size(), 4);
        for (const auto& [slot, binding] : *bindings) {
            inputs.writeWord(static_cast<std::uint32_t>(slot));
            inputs.writeWord(static_cast<std::uint32_t>(binding.set));
            inputs.writeWord(static_cast<std::uint32_t>(binding.binding));
        }
    }
    inputs.writeBytes({reinterpret_cast<const std::uint8_t*>(stage.words->data()), stage.words->size() * sizeof(std::uint32_t)});
    return std::move(inputs.getBytes());
}

Package::Code Translation::view(const Package::Code& code, Package::Stage stage) {
    Package::Code view{.target = code.target};
    Package::Layout kept;
    for (const Package::Block& block : code.layout->blocks) {
        if ((block.stages & Package::stageBit(stage)) != 0) {
            keep(code.blocks, block.slot, view.blocks);
        }
    }
    for (const Package::StorageBuffer& buffer : code.layout->storageBuffers) {
        if (buffer.stage == stage) {
            keep(code.storageBuffers, buffer.slot, view.storageBuffers);
        }
    }
    for (const Package::Texture& texture : code.layout->textures) {
        if (texture.stage == stage) {
            kept.textures.push_back(texture);
            keep(code.textures, texture.slot, view.textures);
        }
    }
    for (const Package::Sampler& sampler : code.layout->samplers) {
        if (sampler.stage == stage) {
            keep(code.samplers, sampler.slot, view.samplers);
        }
    }
    for (const Package::Image& image : code.layout->images) {
        if (image.stage == stage) {
            keep(code.images, image.slot, view.images);
        }
    }
    if (stage == Package::Stage::Fragment) {
        view.tileInputs = code.tileInputs;
    }
    for (const Package::Frame& frame : code.layout->frames) {
        if (frame.stage == stage) {
            kept.frames.push_back(frame);
        }
    }
    view.layout = std::make_shared<const Package::Layout>(std::move(kept));
    return view;
}

// The GLSL targets bind only some kinds of slots, so a slot keeps its binding where the target gives it one.
void Translation::keep(const std::map<int, Package::Binding>& bindings, int slot, std::map<int, Package::Binding>& kept) {
    const auto found = bindings.find(slot);
    if (found != bindings.end()) {
        kept.insert(*found);
    }
}

CompileError Translation::fail(const ShaderSource& source, const ShaderSource::Stage& stage, Package::Target target, std::string_view library, std::string_view reason) {
    std::string flat(reason);
    std::ranges::replace(flat, '\n', ' ');
    while (!flat.empty() && flat.back() == ' ') {
        flat.pop_back();
    }
    return CompileError(source.diagnose(stage.location, std::format("The target \"{}\" cannot translate the {} stage \"{}\", and {} reports \"{}\".", Package::targetName(target), Package::stageName(stage.kind), stage.name, library, flat)));
}

} // namespace haylen::shaderc
