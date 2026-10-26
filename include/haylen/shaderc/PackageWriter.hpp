#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

class ByteWriter;

// Writes packages in the binary format of `docs/format.md`, the same bytes for the same package: a header, the index of the programs and the chunks of their code, each compressed with zstd.
class PackageWriter {
  public:
    // The number of sources that one chunk holds at most, so a program decodes with its neighbors and never with the whole package.
    static constexpr std::size_t kChunkSources = 16;
    static constexpr int kCompressionLevel = 19;

    // Throws `std::invalid_argument` for a package without programs or whose programs hold different targets, and `std::length_error` for one with more items than the format counts.
    [[nodiscard]] static std::vector<std::uint8_t> write(const Package& package);

    // Writes a temporary file next to the path and renames it over the path, so readers never see a partial package. Throws `std::runtime_error`.
    static void save(const Package& package, const std::filesystem::path& path);

  private:
    // Where a source sits in the chunks: its chunk and the range of its code, which its library follows.
    struct Place {
        std::size_t chunk = 0;
        std::size_t offset = 0;
    };

    [[nodiscard]] static std::vector<std::uint8_t> compress(std::span<const std::uint8_t> bytes);
    static void writeProgram(ByteWriter& index, const Package::Program& program);
    static void writeBindings(ByteWriter& index, const std::map<int, Package::Binding>& bindings);
    [[nodiscard]] static std::string temporarySuffix();
};

} // namespace haylen::shaderc
