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

// Writes packages in the binary format of `docs/format.md`, the same bytes for the same package: a header, the index of the programs with their reflections and interfaces once each, and the chunks of their code, each compressed with zstd.
class PackageWriter {
  public:
    // The number of sources that one chunk holds at most, so a program decodes with its neighbors and never with the whole package.
    static constexpr std::size_t kChunkSources = 16;
    static constexpr int kCompressionLevel = 19;

    // The bits of the byte of a property that say that it is a color and that it has a range.
    static constexpr std::uint8_t kColorFlag = 1;
    static constexpr std::uint8_t kRangeFlag = 2;

    // Throws `std::invalid_argument` for a package without programs or whose programs hold different targets, `std::length_error` for one with more items than the format counts, and `std::runtime_error` when zstd fails.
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
    [[nodiscard]] static std::vector<std::uint8_t> describeLayout(const Package::Layout& reflected);
    static void writeMembers(ByteWriter& writer, const std::vector<Package::Member>& members);
    [[nodiscard]] static std::vector<std::uint8_t> describeInterface(const Package::Code& code);
    [[nodiscard]] static std::size_t place(std::map<std::vector<std::uint8_t>, std::size_t>& places, std::vector<std::vector<std::uint8_t>>& table, std::vector<std::uint8_t> entry);
    static void writeBindings(ByteWriter& writer, const std::map<int, Package::Binding>& bindings);
    [[nodiscard]] static std::string temporarySuffix();
};

} // namespace haylen::shaderc
