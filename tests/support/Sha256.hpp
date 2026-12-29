#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace haylen::shaderc::test {

// The SHA-256 of a text in lowercase hexadecimal digits, which names a code in a list that machines compare.
class Sha256 {
  public:
    [[nodiscard]] static std::string of(std::string_view text);

  private:
    using State = std::array<std::uint32_t, 8>;

    static constexpr std::size_t kBlockSize = 64;

    static void addBlock(State& state, std::string_view block);
};

} // namespace haylen::shaderc::test
