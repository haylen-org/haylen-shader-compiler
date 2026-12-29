#include "ByteWriter.hpp"

#include <format>
#include <stdexcept>

namespace haylen::shaderc {

void ByteWriter::writeByte(std::uint8_t value) {
    bytes.push_back(value);
}

void ByteWriter::writeShort(std::uint16_t value) {
    writeByte(static_cast<std::uint8_t>(value));
    writeByte(static_cast<std::uint8_t>(value >> 8U));
}

void ByteWriter::writeWord(std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        writeByte(static_cast<std::uint8_t>(value >> shift));
    }
}

void ByteWriter::writeLong(std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8) {
        writeByte(static_cast<std::uint8_t>(value >> shift));
    }
}

void ByteWriter::writeString(std::string_view value) {
    writeCount(value.size(), 2);
    for (const char character : value) {
        writeByte(static_cast<std::uint8_t>(character));
    }
}

void ByteWriter::writeBytes(std::span<const std::uint8_t> value) {
    bytes.insert(bytes.end(), value.begin(), value.end());
}

void ByteWriter::writeCount(std::size_t count, int width) {
    const std::uint64_t limit = width == 4 ? 0xFFFFFFFFU : (std::uint64_t{1} << (8 * width)) - 1;
    if (count > limit) {
        throw std::length_error(std::format("A package holds at most {} items or bytes where it counts them in {} bytes, and this one has {}.", limit, width, count));
    }
    if (width == 1) {
        writeByte(static_cast<std::uint8_t>(count));
    } else if (width == 2) {
        writeShort(static_cast<std::uint16_t>(count));
    } else {
        writeWord(static_cast<std::uint32_t>(count));
    }
}

} // namespace haylen::shaderc
