#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

class ByteReader;

// Reads the packages that `PackageWriter` writes, with the code of every source decoded and the code of every program given its reflection and interface.
class PackageReader {
  public:
    // Throws `std::runtime_error` for bytes that are no package of this version of the format.
    [[nodiscard]] static Package read(std::span<const std::uint8_t> bytes);
    [[nodiscard]] static Package load(const std::filesystem::path& path);

    // The bytes of the file of a package as they are. Throws `std::runtime_error` for a file that cannot be read.
    [[nodiscard]] static std::vector<std::uint8_t> readFile(const std::filesystem::path& path);

    // Reads a reflection that `PackageWriter::describeLayout` writes.
    [[nodiscard]] static Package::Layout readLayout(ByteReader& index);

  private:
    // An entry of the interfaces of the index: the entry points and bindings of a code, and the stages whose entry points it gives, in their order.
    struct Interface {
        Package::Code code;
        std::vector<Package::Stage> stages;
    };

    [[nodiscard]] static std::vector<std::uint8_t> decompress(std::span<const std::uint8_t> bytes, std::size_t size, std::span<const std::uint8_t> dictionary);
    [[nodiscard]] static std::span<const std::uint8_t> readArea(std::span<const std::uint8_t> area, std::uint32_t offset, std::uint32_t size);
    template <typename Entry> [[nodiscard]] static std::vector<Entry> readTable(ByteReader& index, Entry (*readEntry)(ByteReader&));
    [[nodiscard]] static std::vector<std::shared_ptr<const Package::Layout>> readLayouts(ByteReader& index);
    [[nodiscard]] static std::vector<std::uint32_t> readNumbers(ByteReader& index);
    [[nodiscard]] static std::vector<Package::Attribute> readAttributes(ByteReader& index);
    [[nodiscard]] static Package::Block readBlock(ByteReader& index);
    [[nodiscard]] static Package::StorageBuffer readStorageBuffer(ByteReader& index);
    [[nodiscard]] static std::vector<Package::Texture> readTextures(ByteReader& index);
    [[nodiscard]] static std::vector<Package::Sampler> readSamplers(ByteReader& index);
    [[nodiscard]] static std::vector<Package::Image> readImages(ByteReader& index);
    [[nodiscard]] static std::vector<Package::TileInput> readTileInputs(ByteReader& index);
    [[nodiscard]] static std::vector<Package::Frame> readFrames(ByteReader& index);
    [[nodiscard]] static std::vector<Package::Pair> readPairs(ByteReader& index);
    static void readOutputs(ByteReader& index, Package::Layout& layout);
    [[nodiscard]] static std::vector<Package::Member> readMembers(ByteReader& index);
    [[nodiscard]] static std::vector<std::string> readTexts(ByteReader& index);
    static void readPrograms(ByteReader& index, const std::vector<std::string>& sourcePrograms, Package& package);
    static void readCodes(ByteReader& index, Package& package, const std::vector<Package::Target>& targets, const std::vector<std::shared_ptr<const Package::Layout>>& layouts, const std::vector<Interface>& interfaces);
    [[nodiscard]] static Package::Code readCode(ByteReader& index, const Package::Program& program, std::size_t sources, const std::vector<std::shared_ptr<const Package::Layout>>& layouts, const std::vector<Interface>& interfaces);
    static void checkOrders(ByteReader& index, const std::vector<std::string>& sourcePrograms, const Package& package);
    template <typename Key> static void checkOrder(ByteReader& index, const Package& package, Key keyOf);
    [[nodiscard]] static Interface readInterface(ByteReader& index);
    [[nodiscard]] static std::map<int, Package::Binding> readBindings(ByteReader& index);
    [[nodiscard]] static std::size_t readIndex(std::size_t value, std::size_t count);
};

} // namespace haylen::shaderc
