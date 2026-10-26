#include "support/SpirvModule.hpp"

#include <spirv-tools/libspirv.hpp>

namespace haylen::shaderc::test {

std::optional<std::vector<std::uint32_t>> SpirvModule::decode(std::string_view bytes) {
    if (bytes.empty() || bytes.size() % 4 != 0) {
        return std::nullopt;
    }

    std::vector<std::uint32_t> words(bytes.size() / 4);
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        words[index / 4] |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[index])) << (8 * (index % 4));
    }
    return words;
}

std::optional<std::string> SpirvModule::disassemble(std::string_view bytes) {
    const std::optional<std::vector<std::uint32_t>> words = decode(bytes);
    std::string assembly;
    const spvtools::SpirvTools tools(SPV_ENV_VULKAN_1_1);
    if (!words || !tools.Disassemble(*words, &assembly, SPV_BINARY_TO_TEXT_OPTION_FRIENDLY_NAMES)) {
        return std::nullopt;
    }
    return assembly;
}

} // namespace haylen::shaderc::test
