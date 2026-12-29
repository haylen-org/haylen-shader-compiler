#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace haylen::shaderc {

// The code of a stage, compressed while nothing reads it, since the codes of a package of many variants repeat their parts and take many times the memory of the package. The compression is lossless and gives the same bytes for the same code, so two codes are equal exactly when their compressed bytes are.
class PackedCode {
  public:
    PackedCode() = default;

    // Throws `std::runtime_error` when zstd fails.
    explicit PackedCode(std::string_view code);

    // Decompresses the code. Throws `std::runtime_error` when zstd fails.
    [[nodiscard]] std::string read() const;

    // The size of the code once it is decompressed.
    [[nodiscard]] std::size_t size() const noexcept {
        return length;
    }

    [[nodiscard]] std::size_t hash() const noexcept;

    friend bool operator==(const PackedCode&, const PackedCode&) = default;

  private:
    // The fastest common level of zstd, which packs the code of a stage into about a tenth of its size.
    static constexpr int kCompressionLevel = 1;

    std::string packed;
    std::size_t length = 0;
};

} // namespace haylen::shaderc
