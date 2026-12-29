#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace haylen::shaderc {

// Turns the floats that a stage declares "mediump" into floats of 16 bits, for the targets whose language knows no relaxed precision and needs types of its own for them. SPIR-V marks the results of such code as relaxed, which Vulkan reads as it is.
class HalfFloats {
  public:
    // Returns the module with the math of its relaxed floats in 16 bits and a conversion where a value of 32 bits meets it. The inputs, the outputs, the buffers and what a texture returns keep their types. A module without a relaxed value returns as it is. Throws `std::runtime_error` when the optimizer refuses the module.
    [[nodiscard]] static std::vector<std::uint32_t> lower(const std::vector<std::uint32_t>& words);

  private:
    static constexpr std::size_t kHeaderWords = 5;

    [[nodiscard]] static bool holdsRelaxedValues(const std::vector<std::uint32_t>& words);
};

} // namespace haylen::shaderc
