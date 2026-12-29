#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ShaderSource.hpp"
#include "Translation.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Translates programs into HLSL with SPIRV-Cross, of shader model 5.0 for the target "hlsl5" and of shader model 6.1 for the target "dxil", whose HLSL `DxilCompiler` compiles into DXIL once the package holds every distinct stage. Vertex inputs take the semantic "TEXCOORD" with their location as its index, uniform blocks bind to the "b" registers of their stage, textures and samplers to the "t" and "s" registers of their slots, and the storage buffers and storage images that a compute stage writes to the "u" registers of their stage. Derivatives are fine, as on the other graphics APIs, except the coarse forms of GLSL. Shader model 6.1 reads the subgroup functions as the wave functions of HLSL and the index of the view as "SV_ViewID".
class HlslTranslator {
  public:
    // The profiles of the vertex, fragment and compute stages of each target.
    static constexpr std::array<std::string_view, 3> kHlsl5Profiles = {"vs_5_0", "ps_5_0", "cs_5_0"};
    static constexpr std::array<std::string_view, 3> kDxilProfiles = {"vs_6_1", "ps_6_1", "cs_6_1"};

    // Gives the code of a program the bindings of the target.
    static void bind(Package::Code& code);

    // Translates a stage of a program, whose code `Translation::view` gives, and returns its source with the entry point and the profile in the function. Throws `CompileError`.
    [[nodiscard]] static std::string translate(const Translation::Stage& stage, const Package::Code& view, Package::Function& function, const ShaderSource& source);
};

} // namespace haylen::shaderc
