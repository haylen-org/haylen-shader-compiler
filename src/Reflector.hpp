#pragma once

#include <cstdint>
#include <set>
#include <vector>

#include "Declarations.hpp"
#include "ShaderSource.hpp"
#include "StageCompiler.hpp"
#include "haylen/shaderc/Package.hpp"

namespace spirv_cross {
class Compiler;
struct SPIRType;
} // namespace spirv_cross

namespace haylen::shaderc {

// Reflects a compiled program into the package: its vertex attributes, uniform blocks with their std140 layout, storage buffers with their std430 layout and the members of each that a stage reads, textures, samplers, the texture and sampler pairs that the stages sample with, and its color outputs.
class Reflector {
  public:
    [[nodiscard]] static Package::Layout reflect(const StageCompiler::Result& compiled, const ShaderSource::Program& program, const ShaderSource& source);

  private:
    static void reflectStage(Package::Layout& reflected, const std::vector<std::uint32_t>& words, const Declarations& declarations, const ShaderSource::Stage& stage);
    [[nodiscard]] static std::vector<Package::Member> reflectMembers(const spirv_cross::Compiler& compiler, const spirv_cross::SPIRType& type, const std::vector<Declarations::Member>& members, const std::set<std::uint32_t>& read);
    [[nodiscard]] static std::vector<std::uint32_t> optimize(const std::vector<std::uint32_t>& words);
    [[nodiscard]] static std::set<std::uint32_t> findReadMembers(const spirv_cross::Compiler& optimized, int slot, bool storage);
};

} // namespace haylen::shaderc
