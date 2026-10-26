#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace haylen::shaderc::test {

// Reads the SPIR-V modules of the "spirv" target from the bytes of the package, as a Vulkan device does.
class SpirvModule {
  public:
    // Returns the words of a module, or nothing for bytes that are not whole words.
    [[nodiscard]] static std::optional<std::vector<std::uint32_t>> decode(std::string_view bytes);

    // Returns the module as SPIR-V assembly with the names of its objects, or nothing for bytes that are not a module.
    [[nodiscard]] static std::optional<std::string> disassemble(std::string_view bytes);
};

} // namespace haylen::shaderc::test
