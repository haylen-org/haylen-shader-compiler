#include "haylen/shaderc/PackageReader.hpp"

#include <algorithm>
#include <bit>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

#include <zstd.h>

#include "ByteReader.hpp"
#include "PathText.hpp"
#include "haylen/shaderc/PackageWriter.hpp"

namespace haylen::shaderc {

Package PackageReader::read(std::span<const std::uint8_t> bytes) {
    ByteReader file(bytes);
    const std::span<const std::uint8_t> magic = file.readBytes(Package::kMagic.size());
    if (!std::ranges::equal(magic, Package::kMagic, {}, {}, [](char character) { return static_cast<std::uint8_t>(character); }) || file.readWord() != Package::kVersion) {
        throw std::runtime_error(std::format("The bytes are no Haylen shader package of the format version {}.", Package::kVersion));
    }
    const std::uint32_t packedSize = file.readWord();
    const std::uint32_t indexSize = file.readWord();
    const std::vector<std::uint8_t> indexBytes = decompress(file.readBytes(packedSize), indexSize);

    ByteReader index(indexBytes);
    Package package{.name = index.readString()};
    const std::uint8_t featureCount = index.readByte();
    for (std::uint8_t feature = 0; feature < featureCount; ++feature) {
        Package::Feature read{.name = index.readString()};
        const std::uint8_t defineCount = index.readByte();
        for (std::uint8_t define = 0; define < defineCount; ++define) {
            read.defines.push_back(index.readString());
        }
        package.features.push_back(std::move(read));
    }

    const std::uint16_t propertyCount = index.readShort();
    for (std::uint16_t property = 0; property < propertyCount; ++property) {
        Package::Property read{.name = index.readString()};
        const std::uint8_t flags = index.readByte();
        if ((flags & ~(PackageWriter::kColorFlag | PackageWriter::kRangeFlag)) != 0) {
            throw std::runtime_error(std::format("The property \"{}\" of the package holds flags that the format does not know.", read.name));
        }
        read.color = (flags & PackageWriter::kColorFlag) != 0;
        if ((flags & PackageWriter::kRangeFlag) != 0) {
            const float minimum = std::bit_cast<float>(index.readWord());
            const float maximum = std::bit_cast<float>(index.readWord());
            read.range = Package::Property::Range{.minimum = minimum, .maximum = maximum};
        }
        const std::uint8_t optionCount = index.readByte();
        for (std::uint8_t option = 0; option < optionCount; ++option) {
            read.options.push_back(index.readString());
        }
        read.unit = index.readString();
        read.group = index.readString();
        package.properties.push_back(std::move(read));
    }

    std::vector<Package::Target> targets;
    const std::uint8_t targetCount = index.readByte();
    for (std::uint8_t target = 0; target < targetCount; ++target) {
        targets.push_back(static_cast<Package::Target>(readIndex(index.readByte(), Package::kTargetNames.size())));
    }

    const std::span<const std::uint8_t> chunkArea = bytes.subspan(Package::kMagic.size() + 12 + packedSize);
    std::vector<std::vector<std::uint8_t>> chunks;
    const std::uint32_t chunkCount = index.readWord();
    for (std::uint32_t chunk = 0; chunk < chunkCount; ++chunk) {
        const std::uint32_t offset = index.readWord();
        const std::uint32_t packed = index.readWord();
        const std::uint32_t size = index.readWord();
        if (offset > chunkArea.size() || packed > chunkArea.size() - offset) {
            throw std::runtime_error("A chunk of the package lies past its end.");
        }
        chunks.push_back(decompress(chunkArea.subspan(offset, packed), size));
    }

    const std::uint32_t sourceCount = index.readWord();
    for (std::uint32_t source = 0; source < sourceCount; ++source) {
        const auto target = static_cast<Package::Target>(readIndex(index.readByte(), Package::kTargetNames.size()));
        const std::vector<std::uint8_t>& chunk = chunks[readIndex(index.readWord(), chunks.size())];
        const std::uint32_t offset = index.readWord();
        const std::uint32_t codeSize = index.readWord();
        const std::uint32_t librarySize = index.readWord();
        if (offset > chunk.size() || std::uint64_t{codeSize} + librarySize > chunk.size() - offset) {
            throw std::runtime_error("A source of the package lies past the end of its chunk.");
        }
        const auto start = chunk.begin() + offset;
        package.sources.push_back({.target = target, .code = std::string(start, start + codeSize), .library = std::vector<std::uint8_t>(start + codeSize, start + codeSize + librarySize)});
    }

    std::vector<Package::Layout> layouts;
    const std::uint32_t layoutCount = index.readWord();
    for (std::uint32_t layout = 0; layout < layoutCount; ++layout) {
        layouts.push_back(readLayout(index));
    }

    std::vector<Package::Code> interfaces;
    const std::uint32_t interfaceCount = index.readWord();
    for (std::uint32_t interface = 0; interface < interfaceCount; ++interface) {
        interfaces.push_back(readInterface(index));
    }

    const std::uint32_t programCount = index.readWord();
    for (std::uint32_t program = 0; program < programCount; ++program) {
        std::string name = index.readString();
        std::string source = index.readString();
        Package::Program read{.name = std::move(name), .program = std::move(source), .key = index.readLong()};
        for (const Package::Target target : targets) {
            const int vertex = static_cast<int>(readIndex(index.readWord(), package.sources.size()));
            const int fragment = static_cast<int>(readIndex(index.readWord(), package.sources.size()));
            const Package::Layout& layout = layouts[readIndex(index.readWord(), layouts.size())];
            Package::Code code = interfaces[readIndex(index.readWord(), interfaces.size())];
            code.target = target;
            code.layout = layout;
            code.vertex.source = vertex;
            code.fragment.source = fragment;
            read.targets.push_back(std::move(code));
        }
        package.programs.push_back(std::move(read));
    }
    if (!index.isAtEnd()) {
        throw std::runtime_error("The index of the package holds more than its programs.");
    }
    return package;
}

Package PackageReader::load(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        throw std::runtime_error(std::format("The package \"{}\" cannot be read.", PathText::of(path)));
    }
    const std::vector<char> text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    std::vector<std::uint8_t> bytes(text.size());
    std::ranges::transform(text, bytes.begin(), [](char character) { return static_cast<std::uint8_t>(character); });
    return read(bytes);
}

Package::Layout PackageReader::readLayout(ByteReader& index) {
    Package::Layout layout;
    const std::uint8_t attributes = index.readByte();
    for (std::uint8_t attribute = 0; attribute < attributes; ++attribute) {
        const int location = index.readByte();
        std::string name = index.readString();
        layout.attributes.push_back({.location = location, .name = std::move(name), .type = index.readString()});
    }
    const std::uint8_t blocks = index.readByte();
    for (std::uint8_t block = 0; block < blocks; ++block) {
        Package::Block read{.name = index.readString()};
        read.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
        read.slot = index.readByte();
        read.size = static_cast<int>(index.readWord());
        read.members = readMembers(index);
        layout.blocks.push_back(std::move(read));
    }
    const std::uint8_t storageBuffers = index.readByte();
    for (std::uint8_t buffer = 0; buffer < storageBuffers; ++buffer) {
        Package::StorageBuffer read{.name = index.readString()};
        read.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
        read.slot = index.readByte();
        read.size = static_cast<int>(index.readWord());
        read.stride = static_cast<int>(index.readWord());
        read.members = readMembers(index);
        layout.storageBuffers.push_back(std::move(read));
    }
    const std::uint8_t textures = index.readByte();
    for (std::uint8_t texture = 0; texture < textures; ++texture) {
        Package::Texture read{.name = index.readString()};
        read.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
        read.slot = index.readByte();
        read.type = static_cast<Package::TextureType>(readIndex(index.readByte(), Package::kTextureTypeNames.size()));
        read.sampleType = static_cast<Package::SampleType>(readIndex(index.readByte(), Package::kSampleTypeNames.size()));
        layout.textures.push_back(std::move(read));
    }
    const std::uint8_t samplers = index.readByte();
    for (std::uint8_t sampler = 0; sampler < samplers; ++sampler) {
        Package::Sampler read{.name = index.readString()};
        read.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
        read.slot = index.readByte();
        read.type = static_cast<Package::SamplerType>(readIndex(index.readByte(), Package::kSamplerTypeNames.size()));
        layout.samplers.push_back(std::move(read));
    }
    const std::uint8_t pairs = index.readByte();
    for (std::uint8_t pair = 0; pair < pairs; ++pair) {
        Package::Pair read{.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()))};
        read.texture = index.readByte();
        read.sampler = index.readByte();
        read.name = index.readString();
        layout.pairs.push_back(std::move(read));
    }
    layout.outputs = index.readByte();
    return layout;
}

std::vector<Package::Member> PackageReader::readMembers(ByteReader& index) {
    std::vector<Package::Member> members;
    const std::uint16_t count = index.readShort();
    for (std::uint16_t member = 0; member < count; ++member) {
        std::string name = index.readString();
        std::string type = index.readString();
        const auto elements = static_cast<int>(index.readWord());
        const auto offset = static_cast<int>(index.readWord());
        const auto stride = static_cast<int>(index.readWord());
        members.push_back({.name = std::move(name), .type = std::move(type), .count = elements, .offset = offset, .stride = stride, .read = index.readByte() != 0});
    }
    return members;
}

Package::Code PackageReader::readInterface(ByteReader& index) {
    Package::Code code;
    for (Package::Function* function : {&code.vertex, &code.fragment}) {
        function->entry = index.readString();
        function->profile = index.readString();
    }
    code.blocks = readBindings(index);
    code.storageBuffers = readBindings(index);
    code.textures = readBindings(index);
    code.samplers = readBindings(index);
    const std::uint8_t names = index.readByte();
    for (std::uint8_t name = 0; name < names; ++name) {
        const int slot = index.readByte();
        code.blockNames[slot] = index.readString();
    }
    return code;
}

std::map<int, Package::Binding> PackageReader::readBindings(ByteReader& index) {
    std::map<int, Package::Binding> bindings;
    const std::uint8_t count = index.readByte();
    for (std::uint8_t entry = 0; entry < count; ++entry) {
        const int slot = index.readByte();
        const int set = index.readByte();
        bindings[slot] = {.set = set, .binding = index.readByte()};
    }
    return bindings;
}

std::size_t PackageReader::readIndex(std::size_t value, std::size_t count) {
    if (value >= count) {
        throw std::runtime_error("The package names an item that it does not hold.");
    }
    return value;
}

std::vector<std::uint8_t> PackageReader::decompress(std::span<const std::uint8_t> bytes, std::size_t size) {
    std::vector<std::uint8_t> decoded(size);
    const std::size_t written = ZSTD_decompress(decoded.data(), decoded.size(), bytes.data(), bytes.size());
    if (ZSTD_isError(written) != 0 || written != size) {
        throw std::runtime_error("A part of the package does not decompress to the size it declares.");
    }
    return decoded;
}

} // namespace haylen::shaderc
