#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace haylen::shaderc {

// Reads the numbers and strings that `ByteWriter` writes, and throws `std::runtime_error` for a read past the end.
class ByteReader {
  public:
    explicit ByteReader(std::span<const std::uint8_t> value) noexcept : bytes(value) {}

    [[nodiscard]] std::uint8_t readByte();
    [[nodiscard]] std::uint16_t readShort();
    [[nodiscard]] std::uint32_t readWord();
    [[nodiscard]] std::uint64_t readLong();
    [[nodiscard]] std::string readString();
    [[nodiscard]] std::span<const std::uint8_t> readBytes(std::size_t count);

    // Returns every byte that is left.
    [[nodiscard]] std::span<const std::uint8_t> readRest() noexcept;

    [[nodiscard]] bool isAtEnd() const noexcept {
        return position == bytes.size();
    }

  private:
    std::span<const std::uint8_t> bytes;
    std::size_t position = 0;
};

} // namespace haylen::shaderc
