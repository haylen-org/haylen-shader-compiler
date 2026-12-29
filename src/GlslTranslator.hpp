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

// Translates programs into GLSL 4.30 or GLSL ES with SPIRV-Cross. The target "glsl300es" takes GLSL ES 3.20 for a program that declares a cube array texture, GLSL ES 3.10 for one that declares a multisampled texture, which GLSL ES 3.00 lacks, and GLSL ES 3.00 for every other program, and the target "glsl310es" takes GLSL ES 3.20 for a program that declares a cube array texture and GLSL ES 3.10 for every other one. Every uniform block becomes a uniform block of the std140 layout named after the block without a binding, every storage buffer a buffer of the std430 layout bound at its slot, every storage image an image bound at its slot, every texture and sampler pair one combined sampler named after both, and clip space keeps the depth from 0 to 1 that the source writes, which a GPU device of OpenGL takes through clip control or through the projections it builds.
class GlslTranslator {
  public:
    static constexpr std::uint32_t kDesktopVersion = 430;
    static constexpr std::uint32_t kEmbeddedVersion = 300;
    static constexpr std::uint32_t kEmbeddedMultisampleVersion = 310;
    static constexpr std::uint32_t kEmbeddedCubeArrayVersion = 320;
    static constexpr std::uint32_t kMultiviewViews = 2;

    // Gives the code of a program the names of its uniform blocks and the bindings of its storage buffers and storage images.
    static void bind(Package::Code& code);

    // The version of GLSL of a program, which both of its stages take.
    [[nodiscard]] static std::uint32_t chooseVersion(const Package::Layout& layout, Package::Target target) noexcept;

    // Translates a stage of a program, whose code `Translation::view` gives, into the version of its program and returns its source with the entry point in the function. Throws `CompileError`.
    [[nodiscard]] static std::string translate(const Translation::Stage& stage, const Package::Code& view, std::uint32_t version, Package::Function& function, const ShaderSource& source);

  private:
    // The functions that GLSL ES has from version 3.10 on and that SPIRV-Cross writes for an earlier one too, whose names it keeps from every function of the source.
    static constexpr std::array<std::string_view, 16> kLaterFunctions = {"bitCount", "bitfieldExtract", "bitfieldInsert", "bitfieldReverse", "findLSB", "findMSB", "frexp", "imulExtended", "ldexp", "packSnorm4x8", "packUnorm4x8", "uaddCarry", "umulExtended", "unpackSnorm4x8", "unpackUnorm4x8", "usubBorrow"};

    // Throws `CompileError` for code of GLSL ES 3.00 that calls a function which came later.
    static void checkFunctions(const std::string& text, Package::Target target, const ShaderSource::Stage& stage, const ShaderSource& source);
};

} // namespace haylen::shaderc
