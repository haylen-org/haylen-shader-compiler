#include "MetalTranslator.hpp"

#include <algorithm>

#include <spirv_msl.hpp>

#include "HalfFloats.hpp"
#include "TargetBindings.hpp"

namespace haylen::shaderc {

void MetalTranslator::bind(Package::Code& code) {
    TargetBindings::assignCompact(code);
}

std::uint32_t MetalTranslator::chooseMinor(unsigned requirements, Package::Target target) noexcept {
    const bool macos = target == Package::Target::MslMacos;
    std::uint32_t minor = kVersionMinor;
    if ((requirements & Package::requirementBit(Package::Requirement::Subgroups)) != 0) {
        minor = std::max(minor, macos ? kSubgroupMacosMinor : kSubgroupIosMinor);
    }
    if ((requirements & Package::requirementBit(Package::Requirement::Multiview)) != 0 && !macos) {
        minor = std::max(minor, kMultiviewIosMinor);
    }
    if ((requirements & Package::requirementBit(Package::Requirement::TileRead)) != 0 && macos) {
        minor = std::max(minor, kTileReadMacosMinor);
    }
    return minor;
}

std::string MetalTranslator::translate(const Translation::Stage& stage, const Package::Code& view, Package::Function& function, const ShaderSource& source) {
    const unsigned requirements = stage.requirements;
    try {
        spirv_cross::CompilerMSL compiler(HalfFloats::lower(*stage.words));
        spirv_cross::CompilerMSL::Options options = compiler.get_msl_options();
        options.platform = view.target == Package::Target::MslMacos ? spirv_cross::CompilerMSL::Options::macOS : spirv_cross::CompilerMSL::Options::iOS;
        options.enable_decoration_binding = true;

        // The reductions, scans and votes of SIMD groups run on GPUs of the family Apple 7 and later, whose functions SPIRV-Cross calls.
        if ((requirements & Package::requirementBit(Package::Requirement::Subgroups)) != 0) {
            options.ios_use_simdgroup_functions = true;
        }

        // A vertex stage of a pass of two views draws every instance once for each view and takes the first view and the count of views from the view mask buffer, writing the view into the layer of the attachments, which iOS takes on GPUs with the base instance, of the family Apple 3 and later.
        if ((requirements & Package::requirementBit(Package::Requirement::Multiview)) != 0) {
            options.multiview = true;
            options.multiview_layered_rendering = true;
            options.ios_support_base_vertex_instance = true;
            options.view_mask_buffer_index = kViewMaskBuffer;
        }
        // A fragment stage takes the colors of the pass as inputs with the attribute "color", which Apple GPUs hand it from the memory of the tile.
        if ((requirements & Package::requirementBit(Package::Requirement::TileRead)) != 0) {
            options.use_framebuffer_fetch_subpasses = true;
        }
        options.set_msl_version(kVersionMajor, chooseMinor(requirements, view.target));
        compiler.set_msl_options(options);

        // A stage with a source map names the file and the line of its statements with "#line" directives, which the frame captures of Metal show.
        spirv_cross::CompilerGLSL::Options common = compiler.get_common_options();
        common.emit_line_directives = true;
        compiler.set_common_options(common);
        TargetBindings::apply(compiler, view);

        std::string text = compiler.compile();
        const spirv_cross::EntryPoint entry = compiler.get_entry_points_and_stages().front();
        function.entry = compiler.get_cleansed_entry_point_name(entry.name, entry.execution_model);
        return text;
    } catch (const spirv_cross::CompilerError& error) {
        throw Translation::fail(source, source.stages[stage.stage], view.target, "SPIRV-Cross", error.what());
    }
}

} // namespace haylen::shaderc
