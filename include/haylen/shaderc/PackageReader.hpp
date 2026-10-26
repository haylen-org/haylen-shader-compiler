#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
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

  private:
    [[nodiscard]] static std::vector<std::uint8_t> decompress(std::span<const std::uint8_t> bytes, std::size_t size);
    [[nodiscard]] static Package::Layout readLayout(ByteReader& index);
    [[nodiscard]] static std::vector<Package::Member> readMembers(ByteReader& index);
    [[nodiscard]] static Package::Code readInterface(ByteReader& index);
    [[nodiscard]] static std::map<int, Package::Binding> readBindings(ByteReader& index);
    [[nodiscard]] static std::size_t readIndex(std::size_t value, std::size_t count);
};

} // namespace haylen::shaderc
