#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace haylen::shaderc::test {

// Reads the containers of the "dxil" target, a header with the place of each part, which starts with the four letters of its kind.
class DxilContainer {
  public:
    // Returns the kinds of the parts of a container in their order, or none for bytes whose parts lie outside them.
    [[nodiscard]] static std::vector<std::string> listParts(std::string_view bytes);

  private:
    // The magic, the digest, the version and the size of the container come before the count of its parts, which the offsets of the parts follow.
    static constexpr std::size_t kCountOffset = 28;

    [[nodiscard]] static std::size_t readWord(std::string_view bytes, std::size_t offset);
};

} // namespace haylen::shaderc::test
