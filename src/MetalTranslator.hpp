#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ShaderSource.hpp"
#include "Translation.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Translates programs into the Metal Shading Language of macOS or iOS with SPIRV-Cross. Vertex inputs arrive through "[[stage_in]]" at their locations, and the uniform blocks, storage buffers, textures, storage images and samplers of each stage bind from 0 in the order of their slots, while a tile input arrives at the number of its color attachment.
class MetalTranslator {
  public:
    static constexpr std::uint32_t kVersionMajor = 2;
    static constexpr std::uint32_t kVersionMinor = 0;
    static constexpr std::uint32_t kSubgroupMacosMinor = 1;
    static constexpr std::uint32_t kSubgroupIosMinor = 3;
    static constexpr std::uint32_t kMultiviewIosMinor = 1;
    static constexpr std::uint32_t kTileReadMacosMinor = 3;
    static constexpr std::uint32_t kViewMaskBuffer = 24;

    // Gives the code of a program the bindings of the target.
    static void bind(Package::Code& code);

    // The minor version of the Metal Shading Language of a stage with the requirements for the target, macOS or iOS: Metal 2.1 on macOS and Metal 2.3 on iOS for the functions of SIMD groups, Metal 2.1 on iOS for a pass of two views, and Metal 2.3 on macOS for the colors of the pass.
    [[nodiscard]] static std::uint32_t chooseMinor(unsigned requirements, Package::Target target) noexcept;

    // Translates a stage of a program, whose code `Translation::view` gives, and returns its source with the entry point in the function. Throws `CompileError`.
    [[nodiscard]] static std::string translate(const Translation::Stage& stage, const Package::Code& view, Package::Function& function, const ShaderSource& source);
};

} // namespace haylen::shaderc
