#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace haylen::shaderc {

// Appends the numbers of a package in little-endian order, whatever the order of the machine, and its strings with their length in front.
class ByteWriter {
  public:
    void writeByte(std::uint8_t value);
    void writeShort(std::uint16_t value);
    void writeWord(std::uint32_t value);
    void writeLong(std::uint64_t value);

    // Writes the length as a short and then the bytes. Throws `std::length_error` for a string longer than a short holds.
    void writeString(std::string_view value);
    void writeBytes(std::span<const std::uint8_t> value);

    // Writes a count as a byte, a short or a word. Throws `std::length_error` for a count that the width does not hold.
    void writeCount(std::size_t count, int bytes);

    [[nodiscard]] std::vector<std::uint8_t>& getBytes() noexcept {
        return bytes;
    }

  private:
    std::vector<std::uint8_t> bytes;
};

} // namespace haylen::shaderc
