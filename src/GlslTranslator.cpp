#include "GlslTranslator.hpp"

#include <algorithm>
#include <format>
#include <string>

#include <spirv_glsl.hpp>

#include "CodeText.hpp"

namespace haylen::shaderc {

void GlslTranslator::bind(Package::Code& code) {
    // A renderer binds every uniform block to the binding point of its slot by the name of the block, which it skips for a block that the stages never read and the code leaves out.
    for (const Package::Block& block : code.layout->blocks) {
        code.blockNames[block.slot] = block.name;
    }
    for (const Package::StorageBuffer& buffer : code.layout->storageBuffers) {
        code.storageBuffers[buffer.slot] = {.binding = buffer.slot};
    }
    for (const Package::Image& image : code.layout->images) {
        code.images[image.slot] = {.binding = image.slot};
    }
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

void GlslTranslator::checkFunctions(const std::string& text, Package::Target target, const ShaderSource::Stage& stage, const ShaderSource& source) {
    for (const std::string_view function : kLaterFunctions) {
        if (!CodeText::hasWord(text, function)) {
            continue;
        }

        const auto line = std::ranges::find_if(stage.lines, [function](const ShaderSource::Line& candidate) { return CodeText::hasWord(candidate.text, function); });
        const ShaderSource::Location location = line == stage.lines.end() ? stage.location : ShaderSource::Location{line->file, line->number, static_cast<int>(*CodeText::findWord(line->text, function)) + 1};
        throw CompileError(source.diagnose(location, std::format("The target \"{}\" cannot translate the {} stage \"{}\", since GLSL ES 3.00 lacks the function \"{}\". Write the code without it, or keep it inside \"#ifdef HAYLEN_STORAGE_BUFFERS\", which this target compiles without.", Package::targetName(target), Package::stageName(stage.kind), stage.name, function)));
    }
}

std::string GlslTranslator::translate(const Translation::Stage& stage, const Package::Code& view, std::uint32_t version, Package::Function& function, const ShaderSource& source) {
    const ShaderSource::Stage& written = source.stages[stage.stage];
    function.entry = "main";
    try {
        spirv_cross::CompilerGLSL compiler(*stage.words);
        spirv_cross::CompilerGLSL::Options options = compiler.get_common_options();
        options.version = version;
        options.es = view.target != Package::Target::Glsl430;
        options.enable_420pack_extension = false;
        options.fragment.default_float_precision = spirv_cross::CompilerGLSL::Options::Highp;
        options.fragment.default_int_precision = spirv_cross::CompilerGLSL::Options::Highp;

        // The index of an instance is defined only for draws that start at the instance 0, so it needs no base that a renderer or an extension would have to give.
        options.vertex.support_nonzero_base_instance = false;

        // A vertex stage of a pass of two views declares the count of its views, as the multiview extension of OpenGL needs.
        if ((stage.requirements & Package::requirementBit(Package::Requirement::Multiview)) != 0) {
            options.ovr_multiview_view_count = kMultiviewViews;
        }
        compiler.set_common_options(options);

        // The uniform blocks bind by their names, so they keep no bindings.
        const spirv_cross::ShaderResources resources = compiler.get_shader_resources();
        for (const spirv_cross::Resource& resource : resources.uniform_buffers) {
            compiler.unset_decoration(resource.id, spv::DecorationBinding);
            compiler.unset_decoration(resource.id, spv::DecorationDescriptorSet);
        }

        // Every storage buffer and storage image keeps its slot as its binding, which GLSL 4.30 and GLSL ES 3.10 bind it at.
        for (const spirv_cross::Resource& resource : resources.storage_buffers) {
            compiler.unset_decoration(resource.id, spv::DecorationDescriptorSet);
        }
        for (const spirv_cross::Resource& resource : resources.storage_images) {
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
                throw CompileError(source.diagnose(written.location, std::format("The texture \"{}\" and the sampler \"{}\" combine into \"{}_{}\", which the GLSL targets cannot name. Rename the texture or the sampler.", texture, sampler, texture, sampler)));
            }
        }
        if (options.es && version == kEmbeddedVersion) {
            checkFunctions(text, view.target, written, source);
        }
        return text;
    } catch (const spirv_cross::CompilerError& error) {
        throw Translation::fail(source, written, view.target, "SPIRV-Cross", error.what());
    }
}

} // namespace haylen::shaderc
