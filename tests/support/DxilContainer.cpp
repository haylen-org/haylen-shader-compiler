#include "support/DxilContainer.hpp"

#include <cstdint>
#include <cstring>

namespace haylen::shaderc::test {

std::vector<std::string> DxilContainer::listParts(std::string_view bytes) {
    if (bytes.size() < kCountOffset + 4) {
        return {};
    }
    const std::size_t count = readWord(bytes, kCountOffset);
    if (count > (bytes.size() - kCountOffset - 4) / 4) {
        return {};
    }

    std::vector<std::string> parts;
    for (std::size_t part = 0; part < count; ++part) {
        const std::size_t offset = readWord(bytes, kCountOffset + 4 + part * 4);
        if (offset > bytes.size() - 4) {
            return {};
        }
        parts.emplace_back(bytes.substr(offset, 4));
    }
    return parts;
}

std::size_t DxilContainer::readWord(std::string_view bytes, std::size_t offset) {
    std::uint32_t word = 0;
    std::memcpy(&word, bytes.data() + offset, sizeof(word));
    return word;
}

} // namespace haylen::shaderc::test
