#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ShaderSource.hpp"
#include "StageCompiler.hpp"
#include "Translation.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Translates programs into GLSL 4.30 or GLSL ES with SPIRV-Cross. The target "glsl300es" takes GLSL ES 3.20 for a program that declares a cube array texture, GLSL ES 3.10 for one that declares a multisampled texture, which GLSL ES 3.00 lacks, and GLSL ES 3.00 for every other program, and the target "glsl310es" takes GLSL ES 3.20 for a program that declares a cube array texture and GLSL ES 3.10 for every other one. Every uniform block becomes a uniform block of the std140 layout named after the block without a binding, every storage buffer a read-only buffer of the std430 layout bound at its slot, every texture and sampler pair one combined sampler named after both, and clip space keeps the depth from 0 to 1 that the source writes, which a GPU device of OpenGL takes through clip control or through the projections it builds.
class GlslTranslator {
  public:
    static constexpr std::uint32_t kDesktopVersion = 430;
    static constexpr std::uint32_t kEmbeddedVersion = 300;
    static constexpr std::uint32_t kEmbeddedMultisampleVersion = 310;
    static constexpr std::uint32_t kEmbeddedCubeArrayVersion = 320;

    // Throws `CompileError`.
    [[nodiscard]] static Translation translate(std::string_view name, Package::Layout layout, const StageCompiler::Result& compiled, const ShaderSource& source, const ShaderSource::Program& sourceProgram, Package::Target target);

  private:
    [[nodiscard]] static std::string translateStage(const std::vector<std::uint32_t>& words, Package::Code& code, std::uint32_t version, const ShaderSource& source, const ShaderSource::Stage& stage);
    [[nodiscard]] static std::uint32_t chooseVersion(const Package::Layout& layout, Package::Target target) noexcept;
};

} // namespace haylen::shaderc
