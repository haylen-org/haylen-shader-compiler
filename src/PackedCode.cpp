#include "haylen/shaderc/PackedCode.hpp"

#include <format>
#include <functional>
#include <stdexcept>

#include <zstd.h>

namespace haylen::shaderc {

PackedCode::PackedCode(std::string_view code) : length(code.size()) {
    std::string buffer(ZSTD_compressBound(code.size()), '\0');
    const std::size_t written = ZSTD_compress(buffer.data(), buffer.size(), code.data(), code.size(), kCompressionLevel);
    if (ZSTD_isError(written) != 0) {
        throw std::runtime_error(std::format("The code of a stage cannot be compressed, and zstd reports \"{}\".", ZSTD_getErrorName(written)));
    }
    packed = buffer.substr(0, written);
}

std::string PackedCode::read() const {
    std::string code(length, '\0');
    if (length == 0) {
        return code;
    }
    const std::size_t written = ZSTD_decompress(code.data(), code.size(), packed.data(), packed.size());
    if (ZSTD_isError(written) != 0) {
        throw std::runtime_error(std::format("The code of a stage cannot be decompressed, and zstd reports \"{}\".", ZSTD_getErrorName(written)));
    }
    return code;
}

std::size_t PackedCode::hash() const noexcept {
    return std::hash<std::string_view>{}(packed);
}

} // namespace haylen::shaderc
