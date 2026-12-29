#include "haylen/shaderc/PackageReader.hpp"

#include <algorithm>
#include <bit>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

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
    const std::vector<std::uint8_t> indexBytes = decompress(file.readBytes(packedSize), indexSize, {});

    ByteReader index(indexBytes);
    Package package{.name = index.readString()};
    const std::uint8_t featureCount = index.readByte();
    for (std::uint8_t feature = 0; feature < featureCount; ++feature) {
        Package::Feature read{.name = index.readString()};
        const std::uint8_t defineCount = index.readByte();
        for (std::uint8_t define = 0; define < defineCount; ++define) {
            read.defines.push_back(index.readString());
        }
        read.constant = index.readString();
        package.features.push_back(std::move(read));
    }
    const std::uint8_t switchCount = index.readByte();
    for (std::uint8_t place = 0; place < switchCount; ++place) {
        package.switches.push_back(index.readString());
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

    package.taken = index.readLong();
    const std::uint8_t named = index.readByte();
    if (named > 1) {
        throw std::runtime_error(std::format("The list of the features of the material graph of the package has the kind {}, which is not part of the format.", named));
    }
    if (named == 1) {
        std::vector<std::string>& names = package.graphFeatures.emplace();
        const std::uint8_t nameCount = index.readByte();
        for (std::uint8_t name = 0; name < nameCount; ++name) {
            names.push_back(index.readString());
        }
    }

    std::vector<Package::Target> targets;
    const std::uint8_t targetCount = index.readByte();
    for (std::uint8_t target = 0; target < targetCount; ++target) {
        targets.push_back(static_cast<Package::Target>(readIndex(index.readByte(), Package::kTargetNames.size())));
    }

    const std::span<const std::uint8_t> area = bytes.subspan(Package::kMagic.size() + 12 + packedSize);
    std::vector<std::vector<std::uint8_t>> dictionaries;
    const std::uint8_t dictionaryCount = index.readByte();
    for (std::uint8_t dictionary = 0; dictionary < dictionaryCount; ++dictionary) {
        const std::uint32_t offset = index.readWord();
        const std::uint32_t packed = index.readWord();
        const std::uint32_t size = index.readWord();
        dictionaries.push_back(decompress(readArea(area, offset, packed), size, {}));
    }

    std::vector<std::vector<std::uint8_t>> chunks;
    const std::uint32_t chunkCount = index.readWord();
    for (std::uint32_t chunk = 0; chunk < chunkCount; ++chunk) {
        const std::uint32_t offset = index.readWord();
        const std::uint32_t packed = index.readWord();
        const std::uint32_t size = index.readWord();
        const std::uint8_t dictionary = index.readByte();
        const std::span<const std::uint8_t> compressed = readArea(area, offset, packed);
        chunks.push_back(dictionary == 0 ? decompress(compressed, size, {}) : decompress(compressed, size, dictionaries[readIndex(dictionary - std::size_t{1}, dictionaries.size())]));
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
        package.sources.push_back({.target = target, .code = PackedCode(std::string(start, start + codeSize)), .library = std::vector<std::uint8_t>(start + codeSize, start + codeSize + librarySize)});
    }

    const std::vector<std::shared_ptr<const Package::Layout>> layouts = readLayouts(index);
    const std::vector<Interface> interfaces = readTable(index, readInterface);
    const std::vector<std::string> sourcePrograms = readTexts(index);
    readPrograms(index, sourcePrograms, package);
    readCodes(index, package, targets, layouts, interfaces);
    checkOrders(index, sourcePrograms, package);
    if (!index.isAtEnd()) {
        throw std::runtime_error("The index of the package holds more than its programs and their orders.");
    }
    return package;
}

Package PackageReader::load(const std::filesystem::path& path) {
    return read(readFile(path));
}

std::vector<std::uint8_t> PackageReader::readFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        throw std::runtime_error(std::format("The package \"{}\" cannot be read.", PathText::of(path)));
    }
    const std::vector<char> text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    std::vector<std::uint8_t> bytes(text.size());
    std::ranges::transform(text, bytes.begin(), [](char character) { return static_cast<std::uint8_t>(character); });
    return bytes;
}

std::vector<std::string> PackageReader::readTexts(ByteReader& index) {
    std::vector<std::string> texts;
    const std::uint16_t count = index.readShort();
    for (std::uint16_t text = 0; text < count; ++text) {
        texts.push_back(index.readString());
    }
    return texts;
}

// Every program names its `@program` by its number, its features by its key and the first of its codes, which follow those of the program before it.
void PackageReader::readPrograms(ByteReader& index, const std::vector<std::string>& sourcePrograms, Package& package) {
    std::size_t codes = 0;
    const std::uint32_t count = index.readWord();
    for (std::uint32_t program = 0; program < count; ++program) {
        const std::string& source = sourcePrograms[readIndex(index.readShort(), sourcePrograms.size())];
        const std::uint64_t key = index.readLong();
        const std::uint64_t shown = index.readLong();
        const auto kind = static_cast<Package::Kind>(readIndex(index.readByte(), Package::kKindNames.size()));
        const std::uint8_t requirements = index.readByte();
        if ((shown & ~key) != 0 || (package.features.size() < Package::kMaxFeatures && (key >> package.features.size()) != 0)) {
            throw std::runtime_error(std::format("A program of \"{}\" of the package takes a feature that the package does not hold.", source));
        }

        Package::Program read{.name = Package::nameVariant(source, shown, package.features), .program = source, .key = key, .shown = shown, .kind = kind, .requirements = requirements};
        if (index.readWord() != codes) {
            throw std::runtime_error(std::format("The program \"{}\" of the package holds the code of another program.", read.name));
        }
        read.targets.resize(index.readByte());
        codes += read.targets.size();
        package.programs.push_back(std::move(read));
    }
}

// A program holds the code of the targets of the package that run it, in the order of the targets, and the code of a target holds a source for each stage of the program.
void PackageReader::readCodes(ByteReader& index, Package& package, const std::vector<Package::Target>& targets, const std::vector<std::shared_ptr<const Package::Layout>>& layouts, const std::vector<Interface>& interfaces) {
    std::size_t left = index.readWord();
    for (Package::Program& program : package.programs) {
        if (program.targets.empty() || program.targets.size() > left) {
            throw std::runtime_error(std::format("The program \"{}\" of the package holds more code than the package.", program.name));
        }
        left -= program.targets.size();
        for (Package::Code& code : program.targets) {
            code = readCode(index, program, package.sources.size(), layouts, interfaces);
        }
        if (!Package::holdsItsTargets(program, targets)) {
            throw std::runtime_error(std::format("The program \"{}\" of the package holds the code of other targets than the targets of the package that run it.", program.name));
        }
    }
    if (left != 0) {
        throw std::runtime_error("The package holds code that belongs to no program.");
    }
}

// The entries of the codes take the same bytes each, so the one of a compute program, which has one stage, holds the number 0 for a second one.
Package::Code PackageReader::readCode(ByteReader& index, const Package::Program& program, std::size_t sources, const std::vector<std::shared_ptr<const Package::Layout>>& layouts, const std::vector<Interface>& interfaces) {
    const auto target = static_cast<Package::Target>(readIndex(index.readByte(), Package::kTargetNames.size()));
    const auto first = static_cast<int>(readIndex(index.readWord(), sources));
    const auto second = static_cast<int>(readIndex(index.readWord(), sources));
    const std::shared_ptr<const Package::Layout>& layout = layouts[readIndex(index.readWord(), layouts.size())];
    const Interface& interface = interfaces[readIndex(index.readWord(), interfaces.size())];
    const bool render = program.kind == Package::Kind::Render;
    if (!std::ranges::equal(interface.stages, Package::stagesOf(program.kind)) || (!render && second != 0)) {
        throw std::runtime_error(std::format("The program \"{}\" of the package names other stages than its own.", program.name));
    }

    Package::Code code = interface.code;
    code.target = target;
    code.layout = layout;
    (render ? code.vertex : code.compute).source = first;
    if (render) {
        code.fragment.source = second;
    }
    return code;
}

// The programs follow the order of their names and then the order of their `@program` and key, each program once.
void PackageReader::checkOrders(ByteReader& index, const std::vector<std::string>& sourcePrograms, const Package& package) {
    // clang-format off
    checkOrder(index, package, [](const Package::Program& program) { return std::string_view(program.name); });
    checkOrder(index, package, [&sourcePrograms](const Package::Program& program) {
        return std::pair(std::ranges::find(sourcePrograms, program.program) - sourcePrograms.begin(), program.key);
    });
    // clang-format on
}

template <typename Key> void PackageReader::checkOrder(ByteReader& index, const Package& package, Key keyOf) {
    const Package::Program* previous = nullptr;
    for (std::size_t place = 0; place < package.programs.size(); ++place) {
        const Package::Program& program = package.programs[readIndex(index.readWord(), package.programs.size())];
        if (previous != nullptr && !(keyOf(*previous) < keyOf(program))) {
            throw std::runtime_error(std::format("The program \"{}\" of the package is out of the order that a reader finds it by.", program.name));
        }
        previous = &program;
    }
}

// A table is a count and its entries, each read by the function.
template <typename Entry> std::vector<Entry> PackageReader::readTable(ByteReader& index, Entry (*readEntry)(ByteReader&)) {
    std::vector<Entry> table;
    const std::uint32_t count = index.readWord();
    for (std::uint32_t entry = 0; entry < count; ++entry) {
        table.push_back(readEntry(index));
    }
    return table;
}

// The parts that the reflections share come first, and every reflection names its lists by their numbers.
std::vector<std::shared_ptr<const Package::Layout>> PackageReader::readLayouts(ByteReader& index) {
    const std::vector<Package::Block> blocks = readTable(index, readBlock);
    const std::vector<Package::StorageBuffer> storageBuffers = readTable(index, readStorageBuffer);
    const std::vector<std::vector<Package::Attribute>> attributeLists = readTable(index, readAttributes);
    const std::vector<std::vector<std::uint32_t>> blockLists = readTable(index, readNumbers);
    const std::vector<std::vector<std::uint32_t>> storageLists = readTable(index, readNumbers);
    const std::vector<std::vector<Package::Texture>> textureLists = readTable(index, readTextures);
    const std::vector<std::vector<Package::Sampler>> samplerLists = readTable(index, readSamplers);
    const std::vector<std::vector<Package::Image>> imageLists = readTable(index, readImages);
    const std::vector<std::vector<Package::TileInput>> tileInputLists = readTable(index, readTileInputs);
    const std::vector<std::vector<Package::Frame>> frameLists = readTable(index, readFrames);
    const std::vector<std::vector<Package::Pair>> pairLists = readTable(index, readPairs);

    std::vector<std::shared_ptr<const Package::Layout>> layouts;
    const std::uint32_t layoutCount = index.readWord();
    for (std::uint32_t entry = 0; entry < layoutCount; ++entry) {
        Package::Layout layout;
        layout.attributes = attributeLists[readIndex(index.readWord(), attributeLists.size())];
        for (const std::uint32_t block : blockLists[readIndex(index.readWord(), blockLists.size())]) {
            layout.blocks.push_back(blocks[readIndex(block, blocks.size())]);
        }
        for (const std::uint32_t buffer : storageLists[readIndex(index.readWord(), storageLists.size())]) {
            layout.storageBuffers.push_back(storageBuffers[readIndex(buffer, storageBuffers.size())]);
        }
        layout.textures = textureLists[readIndex(index.readWord(), textureLists.size())];
        layout.samplers = samplerLists[readIndex(index.readWord(), samplerLists.size())];
        layout.images = imageLists[readIndex(index.readWord(), imageLists.size())];
        layout.tileInputs = tileInputLists[readIndex(index.readWord(), tileInputLists.size())];
        layout.frames = frameLists[readIndex(index.readWord(), frameLists.size())];
        layout.pairs = pairLists[readIndex(index.readWord(), pairLists.size())];
        readOutputs(index, layout);
        layouts.push_back(std::make_shared<const Package::Layout>(std::move(layout)));
    }
    return layouts;
}

Package::Layout PackageReader::readLayout(ByteReader& index) {
    Package::Layout layout;
    layout.attributes = readAttributes(index);
    const std::uint8_t blocks = index.readByte();
    for (std::uint8_t block = 0; block < blocks; ++block) {
        layout.blocks.push_back(readBlock(index));
    }
    const std::uint8_t storageBuffers = index.readByte();
    for (std::uint8_t buffer = 0; buffer < storageBuffers; ++buffer) {
        layout.storageBuffers.push_back(readStorageBuffer(index));
    }
    layout.textures = readTextures(index);
    layout.samplers = readSamplers(index);
    layout.images = readImages(index);
    layout.tileInputs = readTileInputs(index);
    layout.frames = readFrames(index);
    layout.pairs = readPairs(index);
    readOutputs(index, layout);
    return layout;
}

std::vector<std::uint32_t> PackageReader::readNumbers(ByteReader& index) {
    std::vector<std::uint32_t> numbers;
    const std::uint8_t count = index.readByte();
    for (std::uint8_t number = 0; number < count; ++number) {
        numbers.push_back(index.readWord());
    }
    return numbers;
}

std::vector<Package::Attribute> PackageReader::readAttributes(ByteReader& index) {
    std::vector<Package::Attribute> attributes;
    const std::uint8_t count = index.readByte();
    for (std::uint8_t attribute = 0; attribute < count; ++attribute) {
        const int location = index.readByte();
        std::string name = index.readString();
        attributes.push_back({.location = location, .name = std::move(name), .type = index.readString()});
    }
    return attributes;
}

Package::Block PackageReader::readBlock(ByteReader& index) {
    Package::Block read{.name = index.readString()};
    read.stages = index.readByte();
    if (read.stages == 0 || (read.stages >> Package::kStageNames.size()) != 0) {
        throw std::runtime_error(std::format("The uniform block \"{}\" of the package is read by stages that the format does not know.", read.name));
    }
    read.slot = index.readByte();
    read.size = static_cast<int>(index.readWord());
    read.members = readMembers(index);
    return read;
}

Package::StorageBuffer PackageReader::readStorageBuffer(ByteReader& index) {
    Package::StorageBuffer read{.name = index.readString()};
    read.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
    read.slot = index.readByte();
    read.size = static_cast<int>(index.readWord());
    read.stride = static_cast<int>(index.readWord());
    read.access = static_cast<Package::Access>(readIndex(index.readByte(), Package::kAccessNames.size()));
    read.members = readMembers(index);
    return read;
}

std::vector<Package::Texture> PackageReader::readTextures(ByteReader& index) {
    std::vector<Package::Texture> textures;
    const std::uint8_t count = index.readByte();
    for (std::uint8_t texture = 0; texture < count; ++texture) {
        Package::Texture read{.name = index.readString()};
        read.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
        read.slot = index.readByte();
        read.type = static_cast<Package::TextureType>(readIndex(index.readByte(), Package::kTextureTypeNames.size()));
        read.sampleType = static_cast<Package::SampleType>(readIndex(index.readByte(), Package::kSampleTypeNames.size()));
        textures.push_back(std::move(read));
    }
    return textures;
}

std::vector<Package::Sampler> PackageReader::readSamplers(ByteReader& index) {
    std::vector<Package::Sampler> samplers;
    const std::uint8_t count = index.readByte();
    for (std::uint8_t sampler = 0; sampler < count; ++sampler) {
        Package::Sampler read{.name = index.readString()};
        read.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
        read.slot = index.readByte();
        read.type = static_cast<Package::SamplerType>(readIndex(index.readByte(), Package::kSamplerTypeNames.size()));
        samplers.push_back(std::move(read));
    }
    return samplers;
}

std::vector<Package::Image> PackageReader::readImages(ByteReader& index) {
    std::vector<Package::Image> images;
    const std::uint8_t count = index.readByte();
    for (std::uint8_t image = 0; image < count; ++image) {
        Package::Image read{.name = index.readString()};
        read.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
        read.slot = index.readByte();
        read.type = static_cast<Package::TextureType>(readIndex(index.readByte(), Package::kTextureTypeNames.size()));
        read.format = static_cast<Package::ImageFormat>(readIndex(index.readByte(), Package::kImageFormatNames.size()));
        read.access = static_cast<Package::Access>(readIndex(index.readByte(), Package::kAccessNames.size()));
        images.push_back(std::move(read));
    }
    return images;
}

std::vector<Package::TileInput> PackageReader::readTileInputs(ByteReader& index) {
    std::vector<Package::TileInput> inputs;
    const std::uint8_t count = index.readByte();
    for (std::uint8_t input = 0; input < count; ++input) {
        Package::TileInput read{.name = index.readString()};
        read.slot = index.readByte();
        read.attachment = index.readByte();
        read.sampleType = static_cast<Package::SampleType>(readIndex(index.readByte(), Package::kSampleTypeNames.size()));
        read.multisampled = readIndex(index.readByte(), 2) == 1;
        inputs.push_back(std::move(read));
    }
    return inputs;
}

std::vector<Package::Frame> PackageReader::readFrames(ByteReader& index) {
    std::vector<Package::Frame> frames;
    const std::uint8_t count = index.readByte();
    for (std::uint8_t frame = 0; frame < count; ++frame) {
        Package::Frame read{.name = index.readString()};
        read.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
        read.texture = index.readByte();
        if (readIndex(index.readByte(), 2) == 1) {
            const int chroma = index.readByte();
            const int conversion = index.readByte();
            read.planes = Package::Frame::Planes{.chroma = chroma, .conversion = conversion};
        }
        frames.push_back(std::move(read));
    }
    return frames;
}

std::vector<Package::Pair> PackageReader::readPairs(ByteReader& index) {
    std::vector<Package::Pair> pairs;
    const std::uint8_t count = index.readByte();
    for (std::uint8_t pair = 0; pair < count; ++pair) {
        Package::Pair read{.stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()))};
        read.texture = index.readByte();
        read.sampler = index.readByte();
        read.name = index.readString();
        pairs.push_back(std::move(read));
    }
    return pairs;
}

void PackageReader::readOutputs(ByteReader& index, Package::Layout& layout) {
    layout.outputs = index.readByte();
    for (int& size : layout.workgroupSize) {
        size = index.readShort();
    }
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

PackageReader::Interface PackageReader::readInterface(ByteReader& index) {
    Interface interface;
    Package::Code& code = interface.code;
    const std::uint8_t functions = index.readByte();
    for (std::uint8_t function = 0; function < functions; ++function) {
        const auto stage = static_cast<Package::Stage>(readIndex(index.readByte(), Package::kStageNames.size()));
        std::string entry = index.readString();
        code.getFunction(stage) = {.entry = std::move(entry), .profile = index.readString()};
        interface.stages.push_back(stage);
    }
    code.blocks = readBindings(index);
    code.storageBuffers = readBindings(index);
    code.textures = readBindings(index);
    code.samplers = readBindings(index);
    code.images = readBindings(index);
    code.tileInputs = readBindings(index);
    const std::uint8_t names = index.readByte();
    for (std::uint8_t name = 0; name < names; ++name) {
        const int slot = index.readByte();
        code.blockNames[slot] = index.readString();
    }
    return interface;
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

// A part that a dictionary compressed decompresses with it, and every other part with an empty one.
std::vector<std::uint8_t> PackageReader::decompress(std::span<const std::uint8_t> bytes, std::size_t size, std::span<const std::uint8_t> dictionary) {
    const std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> context(ZSTD_createDCtx(), &ZSTD_freeDCtx);
    if (!context) {
        throw std::runtime_error("The package cannot be decompressed, since zstd has no memory for it.");
    }
    std::vector<std::uint8_t> decoded(size);
    const std::size_t written = ZSTD_decompress_usingDict(context.get(), decoded.data(), decoded.size(), bytes.data(), bytes.size(), dictionary.data(), dictionary.size());
    if (ZSTD_isError(written) != 0 || written != size) {
        throw std::runtime_error("A part of the package does not decompress to the size it declares.");
    }
    return decoded;
}

std::span<const std::uint8_t> PackageReader::readArea(std::span<const std::uint8_t> area, std::uint32_t offset, std::uint32_t size) {
    if (offset > area.size() || size > area.size() - offset) {
        throw std::runtime_error("A part of the package lies past its end.");
    }
    return area.subspan(offset, size);
}

} // namespace haylen::shaderc
