#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ShaderSource.hpp"
#include "SpirvLines.hpp"
#include "Translation.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Writes programs as SPIR-V 1.0 modules for Vulkan 1.1: the modules of glslang with the bindings of the target, as the bytes of their words from the lowest to the highest. Uniform blocks bind in set 0 at their slots, and storage buffers, storage images, tile inputs, textures and samplers in set 1, the storage buffers 32, the storage images 40, the tile inputs 48 and the samplers 64 after their slots, while the vertex inputs keep their locations.
class SpirvTranslator {
  public:
    // Gives the code of a program the bindings of the target.
    static void bind(Package::Code& code);

    // Writes a stage of a program, whose code `Translation::view` gives, and returns its bytes with the entry point in the function. The ids of the module follow its contents, and without `sourceMap` the module leaves out its names and the other instructions of debug information, which no driver reads. Throws `std::runtime_error` when the optimizer of SPIR-V refuses the module.
    [[nodiscard]] static std::string translate(const Translation::Stage& stage, const Package::Code& view, bool sourceMap, Package::Function& function);

    // Gives the lines of the bytes of a module their files and lines, and the module the text of its stage.
    [[nodiscard]] static std::string restoreLines(std::string_view bytes, const std::vector<SpirvLines::Place>& places, const ShaderSource& source, const ShaderSource::Stage& stage);

  private:
    [[nodiscard]] static std::vector<std::uint32_t> finish(const std::vector<std::uint32_t>& words, bool sourceMap);
    [[nodiscard]] static std::string encode(const std::vector<std::uint32_t>& words);
    [[nodiscard]] static std::vector<std::uint32_t> decode(std::string_view bytes);
};

} // namespace haylen::shaderc
