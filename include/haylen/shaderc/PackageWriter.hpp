#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

class ByteWriter;
class ThreadPool;

// Writes packages in the binary format of `docs/format.md`, the same bytes for the same package: a header, the index of the programs with their reflections and interfaces once each, and the chunks of their code, each compressed with zstd.
class PackageWriter {
  public:
    // The number of sources that one chunk of a target holds at most, so a program decodes with its neighbors and never with the whole package. The bitcode of DXIL shares the fewest bytes with its dictionary, so its chunks hold twice the sources, which repeat each other.
    [[nodiscard]] static constexpr std::size_t chunkSourcesOf(Package::Target target) noexcept {
        return target == Package::Target::Dxil ? 32 : 16;
    }

    // The level of zstd of a package that ships, and the one of a package that a build of every day writes: it takes a third of the time and its package is about a sixth larger.
    static constexpr int kStrongLevel = 19;
    static constexpr int kFastLevel = 9;

    // A target whose sources span more than one chunk and hold at least a hundred times the smallest dictionary compresses its chunks with a dictionary that zstd trains from its sources, of a hundredth of their bytes up to the largest dictionary, so the code that its variants repeat across chunks is stored once.
    static constexpr std::size_t kDictionaryShare = 100;
    static constexpr std::size_t kSmallestDictionary = std::size_t{16} << 10;
    static constexpr std::size_t kLargestDictionary = std::size_t{4} << 20;
    // The trainer reads at most the sources of a target that fit in these bytes, in their order.
    static constexpr std::size_t kTrainingBytes = std::size_t{1} << 30;

    // The bits of the byte of a property that say that it is a color and that it has a range.
    static constexpr std::uint8_t kColorFlag = 1;
    static constexpr std::uint8_t kRangeFlag = 2;

    // Throws `std::invalid_argument` for a package without programs, with a render program that lacks a target of another program or with a program whose targets are out of their order, whose name is not the one of its features or that repeats another one, `std::length_error` for one with more items than the format counts, and `std::runtime_error` when zstd fails.
    [[nodiscard]] static std::vector<std::uint8_t> write(const Package& package, int level = kStrongLevel);

    // Writes the bytes of a package to a temporary file next to the path and renames it over the path, so readers never see a partial package. Throws `std::runtime_error`.
    static void save(std::span<const std::uint8_t> package, const std::filesystem::path& path);

    // The bytes of a reflection in the index, which are the same exactly for equal reflections.
    [[nodiscard]] static std::vector<std::uint8_t> describeLayout(const Package::Layout& reflected);

  private:
    class Digest;
    class Table;
    class LayoutTables;

    // The segments, the matches and the bits of the table of frequencies of the trainer of zstd.
    static constexpr unsigned kSegmentSize = 2048;
    static constexpr unsigned kDmerSize = 8;
    static constexpr unsigned kFrequencyBits = 20;

    // The consecutive sources of one target that compress together, and the size of their code and libraries.
    struct Chunk {
        std::size_t first = 0;
        std::size_t end = 0;
        std::size_t plainSize = 0;
    };

    // The consecutive chunks of one target, the capacity of the dictionary that compresses them, 0 for chunks that compress without one, and the dictionary once it is trained.
    struct Run {
        std::size_t first = 0;
        std::size_t end = 0;
        std::size_t capacity = 0;
        std::vector<std::uint8_t> dictionary{};
    };

    // Where a source sits in the chunks: its chunk and the range of its code, which its library follows.
    struct Place {
        std::size_t chunk = 0;
        std::size_t offset = 0;
    };

    [[nodiscard]] static std::vector<std::uint8_t> compress(std::span<const std::uint8_t> bytes, int level);
    [[nodiscard]] static std::vector<std::uint8_t> compress(std::span<const std::uint8_t> bytes, const Digest& digest);
    [[nodiscard]] static std::vector<Run> findRuns(const Package& package, const std::vector<Chunk>& chunks);
    static void compressRun(const Package& package, const std::vector<Chunk>& chunks, Run& run, int level, ThreadPool& pool, std::vector<std::vector<std::uint8_t>>& compressed);
    [[nodiscard]] static std::vector<std::uint8_t> train(std::span<const std::uint8_t> samples, const std::vector<std::size_t>& sizes, std::size_t capacity);
    [[nodiscard]] static std::vector<std::uint8_t> describeAttributes(const std::vector<Package::Attribute>& attributes);
    [[nodiscard]] static std::vector<std::uint8_t> describeBlock(const Package::Block& block);
    [[nodiscard]] static std::vector<std::uint8_t> describeStorageBuffer(const Package::StorageBuffer& buffer);
    [[nodiscard]] static std::vector<std::uint8_t> describeTextures(const std::vector<Package::Texture>& textures);
    [[nodiscard]] static std::vector<std::uint8_t> describeSamplers(const std::vector<Package::Sampler>& samplers);
    [[nodiscard]] static std::vector<std::uint8_t> describeImages(const std::vector<Package::Image>& images);
    [[nodiscard]] static std::vector<std::uint8_t> describeTileInputs(const std::vector<Package::TileInput>& inputs);
    [[nodiscard]] static std::vector<std::uint8_t> describeFrames(const std::vector<Package::Frame>& frames);
    [[nodiscard]] static std::vector<std::uint8_t> describePairs(const std::vector<Package::Pair>& pairs);
    static void writeOutputs(ByteWriter& writer, const Package::Layout& reflected);
    static void writeMembers(ByteWriter& writer, const std::vector<Package::Member>& members);
    [[nodiscard]] static std::vector<std::uint8_t> describeInterface(const Package::Code& code, Package::Kind kind);
    static void writeBindings(ByteWriter& writer, const std::map<int, Package::Binding>& bindings);
    static void writePrograms(const Package& package, ByteWriter& index);
    static void writeOrders(const Package& package, ByteWriter& index);
    template <typename Key> static void writeOrder(const std::vector<Key>& keys, const Package& package, ByteWriter& index);
    [[nodiscard]] static std::vector<std::string_view> findSourcePrograms(const Package& package);
    [[nodiscard]] static std::string temporarySuffix();
};

} // namespace haylen::shaderc
