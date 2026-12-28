#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "haylen/shaderc/Package.hpp"

namespace spirv_cross {
class Compiler;
} // namespace spirv_cross

namespace haylen::shaderc {

// The bindings that the targets give the uniform block, storage buffer, texture, sampler, storage image and tile input slots of a program, from the layout of its code.
class TargetBindings {
  public:
    static constexpr int kBlockSet = 0;
    static constexpr int kResourceSet = 1;
    static constexpr int kStorageOffset = 32;
    static constexpr int kImageOffset = 40;
    static constexpr int kTileInputOffset = 48;
    static constexpr int kSamplerOffset = 64;

    // Metal numbers the uniform blocks and then the storage buffers, the textures and then the storage images, and the samplers of each stage from 0 in the order of their slots, with one number in both stages for a block that both read, which keeps textures and samplers within the 31 textures and 16 samplers of the oldest Apple GPUs and the buffers of a stage below the vertex buffers of the devices, and gives a tile input the number of its color attachment.
    static void assignCompact(Package::Code& code);

    // HLSL numbers the uniform blocks of each stage from 0 in the order of their slots, with one number in both stages for a block that both read, binds textures and samplers at their slots, the storage buffers that a stage only reads as shader resources 32 after their slots, past the textures, and numbers the storage buffers that a stage writes and then its storage images as unordered access views from 0 in the order of their slots, which keeps them within the 8 views of Direct3D 11.0.
    static void assignPerStage(Package::Code& code);

    // SPIR-V and WGSL bind uniform blocks in set 0 at their slots, and storage buffers, storage images, tile inputs, textures and samplers in set 1, the storage buffers 32, the storage images 40, the tile inputs 48 and the samplers 64 after their slots.
    static void assignSets(Package::Code& code);

    // Decorates the uniform blocks, storage buffers, textures, samplers and storage images of a stage with the bindings of the code, for the translators of SPIRV-Cross, which take the color attachment of a tile input from its own decoration.
    static void apply(spirv_cross::Compiler& compiler, const Package::Code& code);

    // Returns the words of a stage with the descriptor set and the binding of every uniform block, storage buffer, texture, sampler, storage image and tile input replaced by the ones of the code.
    [[nodiscard]] static std::vector<std::uint32_t> rebind(const std::vector<std::uint32_t>& words, const Package::Code& code);

  private:
    [[nodiscard]] static int takeShared(std::array<int, Package::kStageNames.size()>& next, unsigned stages);
};

} // namespace haylen::shaderc
