#include "ByteReader.hpp"

#include <stdexcept>

namespace haylen::shaderc {

std::uint8_t ByteReader::readByte() {
    return readBytes(1).front();
}

std::uint16_t ByteReader::readShort() {
    const std::span<const std::uint8_t> read = readBytes(2);
    return static_cast<std::uint16_t>(read[0] | (read[1] << 8U));
}

std::uint32_t ByteReader::readWord() {
    const std::span<const std::uint8_t> read = readBytes(4);
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < 4; ++index) {
        value |= static_cast<std::uint32_t>(read[index]) << (8U * index);
    }
    return value;
}

std::uint64_t ByteReader::readLong() {
    const std::span<const std::uint8_t> read = readBytes(8);
    std::uint64_t value = 0;
    for (std::size_t index = 0; index < 8; ++index) {
        value |= static_cast<std::uint64_t>(read[index]) << (8U * index);
    }
    return value;
}

std::string ByteReader::readString() {
    const std::span<const std::uint8_t> read = readBytes(readShort());
    return {read.begin(), read.end()};
}

std::span<const std::uint8_t> ByteReader::readBytes(std::size_t count) {
    if (count > bytes.size() - position) {
        throw std::runtime_error("The package ends before its contents.");
    }
    const std::span<const std::uint8_t> read = bytes.subspan(position, count);
    position += count;
    return read;
}

std::span<const std::uint8_t> ByteReader::readRest() noexcept {
    const std::span<const std::uint8_t> rest = bytes.subspan(position);
    position = bytes.size();
    return rest;
}

} // namespace haylen::shaderc
