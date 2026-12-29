#include "HlslTranslator.hpp"

#include <spirv_hlsl.hpp>

#include "SpirvPatcher.hpp"
#include "TargetBindings.hpp"

namespace haylen::shaderc {

void HlslTranslator::bind(Package::Code& code) {
    TargetBindings::assignPerStage(code);
}

std::string HlslTranslator::translate(const Translation::Stage& stage, const Package::Code& view, Package::Function& function, const ShaderSource& source) {
    const ShaderSource::Stage& written = source.stages[stage.stage];
    const bool dxil = view.target == Package::Target::Dxil;
    function.profile = (dxil ? kDxilProfiles : kHlsl5Profiles)[static_cast<std::size_t>(written.kind)];
    try {
        spirv_cross::CompilerHLSL compiler(SpirvPatcher::expandFineWidths(SpirvPatcher::refineDerivatives(*stage.words)));
        spirv_cross::CompilerHLSL::Options options = compiler.get_hlsl_options();
        options.shader_model = dxil ? 61 : 50;
        // Direct3D draws every point one pixel wide, so a stage that writes the point size for the other APIs leaves it out.
        options.point_size_compat = true;
        compiler.set_hlsl_options(options);

        // A stage with a source map names the file and the line of its statements with "#line" directives, which the GPU tools of Direct3D show.
        spirv_cross::CompilerGLSL::Options common = compiler.get_common_options();
        common.emit_line_directives = true;
        compiler.set_common_options(common);
        TargetBindings::apply(compiler, view);

        std::string text = compiler.compile();
        const spirv_cross::EntryPoint entry = compiler.get_entry_points_and_stages().front();
        function.entry = compiler.get_cleansed_entry_point_name(entry.name, entry.execution_model);
        return text;
    } catch (const spirv_cross::CompilerError& error) {
        throw Translation::fail(source, written, view.target, "SPIRV-Cross", error.what());
    }
}

} // namespace haylen::shaderc
