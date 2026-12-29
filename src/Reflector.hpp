#pragma once

#include <cstdint>
#include <vector>

#include "Declarations.hpp"
#include "FrameLowering.hpp"
#include "ReadFinder.hpp"
#include "ShaderSource.hpp"
#include "StageCompiler.hpp"
#include "StageForm.hpp"
#include "haylen/shaderc/Package.hpp"

namespace spirv_cross {
class Compiler;
struct SPIRType;
} // namespace spirv_cross

namespace haylen::shaderc {

// Reflects the compiled stages of a program into the package: its vertex attributes, uniform blocks with their std140 layout, storage buffers with their std430 layout and the members of each that a stage uses, textures, samplers, storage images, tile inputs, the texture and sampler pairs that the stages sample with, its color outputs and the size of its workgroups.
class Reflector {
  public:
    // The part of a layout that one form of a stage gives, with no member read: what the stage declares, and the pairs that its finished SPIR-V, the words of `trimmed`, samples with.
    [[nodiscard]] static Package::Layout reflect(const StageCompiler::Compiled& compiled, const std::vector<std::uint32_t>& trimmed, const StageForm& form, const ShaderSource& source);

    // The layout of the program of the stages, whose members `markReads` then marks with the reads of each stage.
    [[nodiscard]] static Package::Layout join(const std::vector<const Package::Layout*>& stages);

    // Marks the members of the uniform blocks and of the storage buffers of the stage that the stage reads, so a block that both stages share has the members that either reads.
    static void markReads(Package::Layout& reflected, Package::Stage stage, const ReadFinder::Reads& reads);

  private:
    static void reflectFrames(Package::Layout& reflected, FrameLowering::Form form, const Declarations& declarations, const ShaderSource::Stage& stage);
    static void reflectStage(Package::Layout& reflected, const std::vector<std::uint32_t>& words, const Declarations& declarations, const ShaderSource::Stage& stage);
    static void reflectPairs(Package::Layout& reflected, const std::vector<std::uint32_t>& trimmed, Package::Stage stage);
    [[nodiscard]] static std::vector<Package::Member>& findMembers(Package::Layout& reflected, Package::Stage stage, bool storage, int slot);
    [[nodiscard]] static std::vector<Package::Member> reflectMembers(const spirv_cross::Compiler& compiler, const spirv_cross::SPIRType& type, const std::vector<Declarations::Member>& members);
};

} // namespace haylen::shaderc
