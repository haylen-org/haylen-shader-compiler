#include "haylen/shaderc/PackageWriter.hpp"

#include <algorithm>
#include <bit>
#include <format>
#include <fstream>
#include <functional>
#include <memory>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

#include <zstd.h>
#define ZDICT_STATIC_LINKING_ONLY
#include <zdict.h>

#include "ByteWriter.hpp"
#include "PathText.hpp"
#include "ThreadPool.hpp"

namespace haylen::shaderc {

// The digest that zstd makes of a dictionary once, which every thread that compresses a chunk of the dictionary reads.
class PackageWriter::Digest {
  public:
    Digest(std::span<const std::uint8_t> dictionary, int level) : digest(ZSTD_createCDict(dictionary.data(), dictionary.size(), level), &ZSTD_freeCDict) {
        if (!digest) {
            throw std::runtime_error("The dictionary of a target of the package cannot be prepared, since zstd has no memory for it.");
        }
    }

    [[nodiscard]] const ZSTD_CDict* get() const noexcept {
        return digest.get();
    }

  private:
    std::unique_ptr<ZSTD_CDict, decltype(&ZSTD_freeCDict)> digest;
};

// The distinct entries of a table of the index, in the order that they first come.
class PackageWriter::Table {
  public:
    // Returns the number of an entry, adding it when the table lacks it.
    std::size_t place(std::vector<std::uint8_t> entry) {
        const auto [found, added] = places.try_emplace(std::move(entry), entries.size());
        if (added) {
            entries.push_back(&found->first);
        }
        return found->second;
    }

    void write(ByteWriter& index) const {
        index.writeCount(entries.size(), 4);
        for (const std::vector<std::uint8_t>* entry : entries) {
            index.writeBytes(*entry);
        }
    }

  private:
    std::map<std::vector<std::uint8_t>, std::size_t> places;
    std::vector<const std::vector<std::uint8_t>*> entries;
};

// The reflections of the index. The variants of a program differ in few of their parts, so every distinct block, storage buffer and list of parts is stored once, and a reflection names its lists by their numbers.
class PackageWriter::LayoutTables {
  public:
    std::size_t place(const Package::Layout& layout) {
        ByteWriter blockList;
        blockList.writeCount(layout.blocks.size(), 1);
        for (const Package::Block& block : layout.blocks) {
            blockList.writeCount(blocks.place(describeBlock(block)), 4);
        }
        ByteWriter storageList;
        storageList.writeCount(layout.storageBuffers.size(), 1);
        for (const Package::StorageBuffer& buffer : layout.storageBuffers) {
            storageList.writeCount(storageBuffers.place(describeStorageBuffer(buffer)), 4);
        }

        ByteWriter row;
        row.writeCount(attributeLists.place(describeAttributes(layout.attributes)), 4);
        row.writeCount(blockLists.place(std::move(blockList.getBytes())), 4);
        row.writeCount(storageLists.place(std::move(storageList.getBytes())), 4);
        row.writeCount(textureLists.place(describeTextures(layout.textures)), 4);
        row.writeCount(samplerLists.place(describeSamplers(layout.samplers)), 4);
        row.writeCount(imageLists.place(describeImages(layout.images)), 4);
        row.writeCount(tileInputLists.place(describeTileInputs(layout.tileInputs)), 4);
        row.writeCount(frameLists.place(describeFrames(layout.frames)), 4);
        row.writeCount(pairLists.place(describePairs(layout.pairs)), 4);
        writeOutputs(row, layout);
        return layouts.place(std::move(row.getBytes()));
    }

    // The parts come before what names them, so a reader checks every number as it reads it.
    void write(ByteWriter& index) const {
        for (const Table* table : {&blocks, &storageBuffers, &attributeLists, &blockLists, &storageLists, &textureLists, &samplerLists, &imageLists, &tileInputLists, &frameLists, &pairLists, &layouts}) {
            table->write(index);
        }
    }

  private:
    Table blocks;
    Table storageBuffers;
    Table attributeLists;
    Table blockLists;
    Table storageLists;
    Table textureLists;
    Table samplerLists;
    Table imageLists;
    Table tileInputLists;
    Table frameLists;
    Table pairLists;
    Table layouts;
};

std::vector<std::uint8_t> PackageWriter::write(const Package& package, int level) {
    if (package.programs.empty()) {
        throw std::invalid_argument("A package holds at least one program.");
    }

    ByteWriter index;
    index.writeString(package.name);
    index.writeCount(package.features.size(), 1);
    for (const Package::Feature& feature : package.features) {
        index.writeString(feature.name);
        index.writeCount(feature.defines.size(), 1);
        for (const std::string& define : feature.defines) {
            index.writeString(define);
        }
        index.writeString(feature.constant);
    }
    index.writeCount(package.switches.size(), 1);
    for (const std::string& name : package.switches) {
        index.writeString(name);
    }

    // A property keeps its color and range in the bits of a byte, the numbers of its range only when it has one.
    index.writeCount(package.properties.size(), 2);
    for (const Package::Property& property : package.properties) {
        index.writeString(property.name);
        index.writeByte(static_cast<std::uint8_t>((property.color ? kColorFlag : 0U) | (property.range ? kRangeFlag : 0U)));
        if (property.range) {
            index.writeWord(std::bit_cast<std::uint32_t>(property.range->minimum));
            index.writeWord(std::bit_cast<std::uint32_t>(property.range->maximum));
        }
        index.writeCount(property.options.size(), 1);
        for (const std::string& option : property.options) {
            index.writeString(option);
        }
        index.writeString(property.unit);
        index.writeString(property.group);
    }

    index.writeLong(package.taken);
    index.writeByte(package.graphFeatures ? 1 : 0);
    if (package.graphFeatures) {
        index.writeCount(package.graphFeatures->size(), 1);
        for (const std::string& feature : *package.graphFeatures) {
            index.writeString(feature);
        }
    }

    // The index lists the targets of the programs once, in their order, and every program holds the code of those that run it.
    std::set<Package::Target> held;
    for (const Package::Program& program : package.programs) {
        for (const Package::Code& code : program.targets) {
            held.insert(code.target);
        }
    }
    const std::vector<Package::Target> targets(held.begin(), held.end());
    index.writeCount(targets.size(), 1);
    for (const Package::Target target : targets) {
        index.writeByte(static_cast<std::uint8_t>(target));
    }
    for (const Package::Program& program : package.programs) {
        if (!Package::holdsItsTargets(program, targets)) {
            throw std::invalid_argument(std::format("The program \"{}\" holds the code of other targets than the targets of the package that run it, or holds them out of their order.", program.name));
        }
    }

    // The sources split into chunks of consecutive sources of one target, at most as many as the chunks of the target hold, and every chunk holds the code of its sources, each followed by its library.
    std::vector<Chunk> chunks;
    std::vector<Place> places;
    for (std::size_t source = 0; source < package.sources.size(); ++source) {
        const Package::Source& read = package.sources[source];
        if (chunks.empty() || chunks.back().end - chunks.back().first == chunkSourcesOf(read.target) || package.sources[source - 1].target != read.target) {
            chunks.push_back({.first = source, .end = source});
        }
        Chunk& chunk = chunks.back();
        places.push_back({.chunk = chunks.size() - 1, .offset = chunk.plainSize});
        chunk.end = source + 1;
        chunk.plainSize += read.code.size() + read.library.size();
    }

    // The chunks compress on every processor, since the compression takes most of the time of a large package. A chunk without a dictionary gathers its plain bytes only while it compresses, and the chunks of a target with a dictionary compress from the one copy of the sources of the target that trains it, so the package holds at most a second copy of the code of one target.
    std::vector<std::vector<std::uint8_t>> compressed(chunks.size());
    std::vector<Run> runs = findRuns(package, chunks);
    std::vector<std::size_t> plainChunks;
    for (const Run& run : runs) {
        for (std::size_t chunk = run.first; run.capacity == 0 && chunk < run.end; ++chunk) {
            plainChunks.push_back(chunk);
        }
    }
    ThreadPool pool(0);
    // clang-format off
    pool.run(plainChunks.size(), [&package, &chunks, &plainChunks, &compressed, level](std::size_t index) {
        const Chunk& chunk = chunks[plainChunks[index]];
        std::vector<std::uint8_t> plain;
        plain.reserve(chunk.plainSize);
        for (std::size_t source = chunk.first; source < chunk.end; ++source) {
            const Package::Source& read = package.sources[source];
            const std::string code = read.code.read();
            plain.insert(plain.end(), code.begin(), code.end());
            plain.insert(plain.end(), read.library.begin(), read.library.end());
        }
        compressed[plainChunks[index]] = compress(plain, level);
    });
    // clang-format on
    for (Run& run : runs) {
        if (run.capacity != 0) {
            compressRun(package, chunks, run, level, pool, compressed);
        }
    }

    // The dictionaries come first in the area after the index, each compressed on its own, and the chunks follow them.
    std::vector<std::vector<std::uint8_t>> dictionaries;
    std::vector<std::size_t> dictionaryLengths;
    std::vector<std::uint8_t> chunkDictionaries(chunks.size(), 0);
    for (const Run& run : runs) {
        if (run.dictionary.empty()) {
            continue;
        }
        dictionaries.push_back(compress(run.dictionary, level));
        dictionaryLengths.push_back(run.dictionary.size());
        std::fill(chunkDictionaries.begin() + static_cast<std::ptrdiff_t>(run.first), chunkDictionaries.begin() + static_cast<std::ptrdiff_t>(run.end), static_cast<std::uint8_t>(dictionaries.size()));
    }

    std::size_t offset = 0;
    index.writeCount(dictionaries.size(), 1);
    for (std::size_t dictionary = 0; dictionary < dictionaries.size(); ++dictionary) {
        index.writeCount(offset, 4);
        index.writeCount(dictionaries[dictionary].size(), 4);
        index.writeCount(dictionaryLengths[dictionary], 4);
        offset += dictionaries[dictionary].size();
    }
    index.writeCount(chunks.size(), 4);
    for (std::size_t chunk = 0; chunk < chunks.size(); ++chunk) {
        index.writeCount(offset, 4);
        index.writeCount(compressed[chunk].size(), 4);
        index.writeCount(chunks[chunk].plainSize, 4);
        index.writeByte(chunkDictionaries[chunk]);
        offset += compressed[chunk].size();
    }

    index.writeCount(package.sources.size(), 4);
    for (std::size_t source = 0; source < package.sources.size(); ++source) {
        index.writeByte(static_cast<std::uint8_t>(package.sources[source].target));
        index.writeCount(places[source].chunk, 4);
        index.writeCount(places[source].offset, 4);
        index.writeCount(package.sources[source].code.size(), 4);
        index.writeCount(package.sources[source].library.size(), 4);
    }

    // The reflections, the parts they share and the interfaces of the codes of the programs are each stored once, in the order the programs first use them. The codes that share a reflection find its place without writing it again.
    std::unordered_map<const Package::Layout*, std::size_t> layoutsWritten;
    LayoutTables layouts;
    Table interfaces;
    ByteWriter codes;
    std::size_t codeCount = 0;
    for (const Package::Program& program : package.programs) {
        const bool render = program.kind == Package::Kind::Render;
        for (const Package::Code& code : program.targets) {
            codes.writeByte(static_cast<std::uint8_t>(code.target));
            codes.writeCount(static_cast<std::size_t>(render ? code.vertex.source : code.compute.source), 4);
            codes.writeCount(render ? static_cast<std::size_t>(code.fragment.source) : 0, 4);
            const auto [written, added] = layoutsWritten.try_emplace(code.layout.get());
            if (added) {
                written->second = layouts.place(*code.layout);
            }
            codes.writeCount(written->second, 4);
            codes.writeCount(interfaces.place(describeInterface(code, program.kind)), 4);
        }
        codeCount += program.targets.size();
    }

    layouts.write(index);
    interfaces.write(index);
    writePrograms(package, index);
    index.writeCount(codeCount, 4);
    index.writeBytes(codes.getBytes());
    writeOrders(package, index);

    const std::vector<std::uint8_t> packedIndex = compress(index.getBytes(), level);
    ByteWriter file;
    file.writeBytes({reinterpret_cast<const std::uint8_t*>(Package::kMagic.data()), Package::kMagic.size()});
    file.writeWord(Package::kVersion);
    file.writeCount(packedIndex.size(), 4);
    file.writeCount(index.getBytes().size(), 4);
    file.writeBytes(packedIndex);
    for (const std::vector<std::uint8_t>& dictionary : dictionaries) {
        file.writeBytes(dictionary);
    }
    for (const std::vector<std::uint8_t>& chunk : compressed) {
        file.writeBytes(chunk);
    }
    return std::move(file.getBytes());
}

// The entries of the programs take the same bytes each, so a reader finds one by its number and reads no other.
void PackageWriter::writePrograms(const Package& package, ByteWriter& index) {
    const std::vector<std::string_view> names = findSourcePrograms(package);
    index.writeCount(names.size(), 2);
    for (const std::string_view name : names) {
        index.writeString(name);
    }

    index.writeCount(package.programs.size(), 4);
    std::size_t first = 0;
    for (const Package::Program& program : package.programs) {
        index.writeCount(static_cast<std::size_t>(std::ranges::find(names, program.program) - names.begin()), 2);
        index.writeLong(program.key);
        index.writeLong(program.shown);
        index.writeByte(static_cast<std::uint8_t>(program.kind));
        index.writeByte(static_cast<std::uint8_t>(program.requirements));
        index.writeCount(first, 4);
        index.writeCount(program.targets.size(), 1);
        first += program.targets.size();
    }
}

// The numbers of the programs in the order of their names and in the order of their `@program` and key, where a reader finds a program in a few steps.
void PackageWriter::writeOrders(const Package& package, ByteWriter& index) {
    const std::vector<std::string_view> sourcePrograms = findSourcePrograms(package);
    std::vector<std::string_view> names;
    std::vector<std::pair<std::size_t, std::uint64_t>> keys;
    names.reserve(package.programs.size());
    keys.reserve(package.programs.size());
    for (const Package::Program& program : package.programs) {
        if ((program.shown & ~program.key) != 0 || program.name != Package::nameVariant(program.program, program.shown, package.features)) {
            throw std::invalid_argument(std::format("The program \"{}\" is not named after its \"@program\" and the features that it takes.", program.name));
        }
        names.emplace_back(program.name);
        keys.emplace_back(static_cast<std::size_t>(std::ranges::find(sourcePrograms, program.program) - sourcePrograms.begin()), program.key);
    }

    writeOrder(names, package, index);
    writeOrder(keys, package, index);
}

template <typename Key> void PackageWriter::writeOrder(const std::vector<Key>& keys, const Package& package, ByteWriter& index) {
    std::vector<std::size_t> order(keys.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::sort(order, {}, [&keys](std::size_t program) -> const Key& { return keys[program]; });
    for (std::size_t place = 0; place < order.size(); ++place) {
        if (place > 0 && keys[order[place - 1]] == keys[order[place]]) {
            throw std::invalid_argument(std::format("The programs \"{}\" and \"{}\" have the same name or take the same features of one \"@program\".", package.programs[order[place - 1]].name, package.programs[order[place]].name));
        }
        index.writeCount(order[place], 4);
    }
}

// The names that `@program` gives the programs, in the order that the programs first take them.
std::vector<std::string_view> PackageWriter::findSourcePrograms(const Package& package) {
    std::vector<std::string_view> names;
    for (const Package::Program& program : package.programs) {
        if (std::ranges::find(names, program.program) == names.end()) {
            names.emplace_back(program.program);
        }
    }
    return names;
}

std::vector<std::uint8_t> PackageWriter::compress(std::span<const std::uint8_t> bytes, const Digest& digest) {
    const std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> context(ZSTD_createCCtx(), &ZSTD_freeCCtx);
    if (!context) {
        throw std::runtime_error("The package cannot be compressed, since zstd has no memory for it.");
    }
    std::vector<std::uint8_t> packed(ZSTD_compressBound(bytes.size()));
    const std::size_t size = ZSTD_compress_usingCDict(context.get(), packed.data(), packed.size(), bytes.data(), bytes.size(), digest.get());
    if (ZSTD_isError(size) != 0) {
        throw std::runtime_error(std::format("The package cannot be compressed, and zstd reports \"{}\".", ZSTD_getErrorName(size)));
    }
    return {packed.begin(), packed.begin() + static_cast<std::ptrdiff_t>(size)};
}

std::vector<std::uint8_t> PackageWriter::compress(std::span<const std::uint8_t> bytes, int level) {
    std::vector<std::uint8_t> packed(ZSTD_compressBound(bytes.size()));
    const std::size_t size = ZSTD_compress(packed.data(), packed.size(), bytes.data(), bytes.size(), level);
    if (ZSTD_isError(size) != 0) {
        throw std::runtime_error(std::format("The package cannot be compressed, and zstd reports \"{}\".", ZSTD_getErrorName(size)));
    }
    // The bound of zstd is about the plain size, so the compressed bytes move into a buffer of their own size.
    return {packed.begin(), packed.begin() + static_cast<std::ptrdiff_t>(size)};
}

// The chunks of each target form a run, which takes a dictionary of a hundredth of the bytes of its sources when that reaches the smallest dictionary and the run spans more than one chunk.
std::vector<PackageWriter::Run> PackageWriter::findRuns(const Package& package, const std::vector<Chunk>& chunks) {
    std::vector<Run> runs;
    std::size_t plainSize = 0;
    for (std::size_t chunk = 0; chunk < chunks.size(); ++chunk) {
        if (runs.empty() || package.sources[chunks[chunk].first].target != package.sources[chunks[runs.back().first].first].target) {
            plainSize = 0;
            runs.push_back({.first = chunk, .end = chunk});
        }
        Run& run = runs.back();
        run.end = chunk + 1;
        plainSize += chunks[chunk].plainSize;
        const std::size_t capacity = std::min(plainSize / kDictionaryShare, kLargestDictionary);
        run.capacity = run.end - run.first > 1 && capacity >= kSmallestDictionary ? capacity : 0;
    }
    return runs;
}

// The sources of the run, each code and each library a sample, train its dictionary, and its chunks compress on every processor with the one digest of the dictionary that zstd makes for them.
void PackageWriter::compressRun(const Package& package, const std::vector<Chunk>& chunks, Run& run, int level, ThreadPool& pool, std::vector<std::vector<std::uint8_t>>& compressed) {
    // The samples are the first parts of the run that fit in the bytes of the trainer, which reads them from the start of the plain bytes.
    std::vector<std::uint8_t> plain;
    std::vector<std::size_t> starts;
    std::vector<std::size_t> samples;
    std::size_t sampled = 0;
    std::size_t plainSize = 0;
    for (std::size_t chunk = run.first; chunk < run.end; ++chunk) {
        plainSize += chunks[chunk].plainSize;
    }
    plain.reserve(plainSize);
    for (std::size_t chunk = run.first; chunk < run.end; ++chunk) {
        starts.push_back(plain.size());
        for (std::size_t source = chunks[chunk].first; source < chunks[chunk].end; ++source) {
            const Package::Source& read = package.sources[source];
            const std::string text = read.code.read();
            const std::span<const std::uint8_t> code(reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
            for (const std::span<const std::uint8_t> part : {code, std::span<const std::uint8_t>(read.library)}) {
                plain.insert(plain.end(), part.begin(), part.end());
                if (!part.empty() && sampled + part.size() == plain.size() && plain.size() <= kTrainingBytes) {
                    samples.push_back(part.size());
                    sampled = plain.size();
                }
            }
        }
    }

    run.dictionary = train({plain.data(), sampled}, samples, run.capacity);
    const Digest digest(run.dictionary, level);
    // clang-format off
    pool.run(run.end - run.first, [&run, &chunks, &plain, &starts, &digest, &compressed](std::size_t index) {
        const std::size_t chunk = run.first + index;
        compressed[chunk] = compress(std::span<const std::uint8_t>(plain).subspan(starts[index], chunks[chunk].plainSize), digest);
    });
    // clang-format on
}

// The parameters of the trainer are fixed and it reads every sample, so the same sources always train the same dictionary. It measures the tables of the dictionary on the samples at the default level of zstd, which keeps it quick, whatever level the chunks compress at.
std::vector<std::uint8_t> PackageWriter::train(std::span<const std::uint8_t> samples, const std::vector<std::size_t>& sizes, std::size_t capacity) {
    ZDICT_fastCover_params_t parameters{};
    parameters.k = kSegmentSize;
    parameters.d = kDmerSize;
    parameters.f = kFrequencyBits;
    parameters.accel = 1;
    parameters.splitPoint = 1.0;
    parameters.zParams.compressionLevel = ZSTD_CLEVEL_DEFAULT;
    std::vector<std::uint8_t> dictionary(capacity);
    const std::size_t size = ZDICT_trainFromBuffer_fastCover(dictionary.data(), dictionary.size(), samples.data(), sizes.data(), static_cast<unsigned>(sizes.size()), parameters);
    if (ZDICT_isError(size) != 0) {
        throw std::runtime_error(std::format("The dictionary of a target of the package cannot be trained, and zstd reports \"{}\".", ZDICT_getErrorName(size)));
    }
    dictionary.resize(size);
    return dictionary;
}

std::vector<std::uint8_t> PackageWriter::describeLayout(const Package::Layout& reflected) {
    ByteWriter layout;
    layout.writeBytes(describeAttributes(reflected.attributes));
    layout.writeCount(reflected.blocks.size(), 1);
    for (const Package::Block& block : reflected.blocks) {
        layout.writeBytes(describeBlock(block));
    }
    layout.writeCount(reflected.storageBuffers.size(), 1);
    for (const Package::StorageBuffer& buffer : reflected.storageBuffers) {
        layout.writeBytes(describeStorageBuffer(buffer));
    }
    layout.writeBytes(describeTextures(reflected.textures));
    layout.writeBytes(describeSamplers(reflected.samplers));
    layout.writeBytes(describeImages(reflected.images));
    layout.writeBytes(describeTileInputs(reflected.tileInputs));
    layout.writeBytes(describeFrames(reflected.frames));
    layout.writeBytes(describePairs(reflected.pairs));
    writeOutputs(layout, reflected);
    return std::move(layout.getBytes());
}

std::vector<std::uint8_t> PackageWriter::describeAttributes(const std::vector<Package::Attribute>& attributes) {
    ByteWriter list;
    list.writeCount(attributes.size(), 1);
    for (const Package::Attribute& attribute : attributes) {
        list.writeCount(static_cast<std::size_t>(attribute.location), 1);
        list.writeString(attribute.name);
        list.writeString(attribute.type);
    }
    return std::move(list.getBytes());
}

std::vector<std::uint8_t> PackageWriter::describeBlock(const Package::Block& block) {
    ByteWriter described;
    described.writeString(block.name);
    described.writeByte(static_cast<std::uint8_t>(block.stages));
    described.writeCount(static_cast<std::size_t>(block.slot), 1);
    described.writeCount(static_cast<std::size_t>(block.size), 4);
    writeMembers(described, block.members);
    return std::move(described.getBytes());
}

std::vector<std::uint8_t> PackageWriter::describeStorageBuffer(const Package::StorageBuffer& buffer) {
    ByteWriter described;
    described.writeString(buffer.name);
    described.writeByte(static_cast<std::uint8_t>(buffer.stage));
    described.writeCount(static_cast<std::size_t>(buffer.slot), 1);
    described.writeCount(static_cast<std::size_t>(buffer.size), 4);
    described.writeCount(static_cast<std::size_t>(buffer.stride), 4);
    described.writeByte(static_cast<std::uint8_t>(buffer.access));
    writeMembers(described, buffer.members);
    return std::move(described.getBytes());
}

std::vector<std::uint8_t> PackageWriter::describeTextures(const std::vector<Package::Texture>& textures) {
    ByteWriter list;
    list.writeCount(textures.size(), 1);
    for (const Package::Texture& texture : textures) {
        list.writeString(texture.name);
        list.writeByte(static_cast<std::uint8_t>(texture.stage));
        list.writeCount(static_cast<std::size_t>(texture.slot), 1);
        list.writeByte(static_cast<std::uint8_t>(texture.type));
        list.writeByte(static_cast<std::uint8_t>(texture.sampleType));
    }
    return std::move(list.getBytes());
}

std::vector<std::uint8_t> PackageWriter::describeSamplers(const std::vector<Package::Sampler>& samplers) {
    ByteWriter list;
    list.writeCount(samplers.size(), 1);
    for (const Package::Sampler& sampler : samplers) {
        list.writeString(sampler.name);
        list.writeByte(static_cast<std::uint8_t>(sampler.stage));
        list.writeCount(static_cast<std::size_t>(sampler.slot), 1);
        list.writeByte(static_cast<std::uint8_t>(sampler.type));
    }
    return std::move(list.getBytes());
}

std::vector<std::uint8_t> PackageWriter::describeImages(const std::vector<Package::Image>& images) {
    ByteWriter list;
    list.writeCount(images.size(), 1);
    for (const Package::Image& image : images) {
        list.writeString(image.name);
        list.writeByte(static_cast<std::uint8_t>(image.stage));
        list.writeCount(static_cast<std::size_t>(image.slot), 1);
        list.writeByte(static_cast<std::uint8_t>(image.type));
        list.writeByte(static_cast<std::uint8_t>(image.format));
        list.writeByte(static_cast<std::uint8_t>(image.access));
    }
    return std::move(list.getBytes());
}

std::vector<std::uint8_t> PackageWriter::describeTileInputs(const std::vector<Package::TileInput>& inputs) {
    ByteWriter list;
    list.writeCount(inputs.size(), 1);
    for (const Package::TileInput& input : inputs) {
        list.writeString(input.name);
        list.writeCount(static_cast<std::size_t>(input.slot), 1);
        list.writeCount(static_cast<std::size_t>(input.attachment), 1);
        list.writeByte(static_cast<std::uint8_t>(input.sampleType));
        list.writeByte(input.multisampled ? 1 : 0);
    }
    return std::move(list.getBytes());
}

std::vector<std::uint8_t> PackageWriter::describeFrames(const std::vector<Package::Frame>& frames) {
    ByteWriter list;
    list.writeCount(frames.size(), 1);
    for (const Package::Frame& frame : frames) {
        list.writeString(frame.name);
        list.writeByte(static_cast<std::uint8_t>(frame.stage));
        list.writeCount(static_cast<std::size_t>(frame.texture), 1);
        list.writeByte(frame.planes ? 1 : 0);
        if (frame.planes) {
            list.writeCount(static_cast<std::size_t>(frame.planes->chroma), 1);
            list.writeCount(static_cast<std::size_t>(frame.planes->conversion), 1);
        }
    }
    return std::move(list.getBytes());
}

std::vector<std::uint8_t> PackageWriter::describePairs(const std::vector<Package::Pair>& pairs) {
    ByteWriter list;
    list.writeCount(pairs.size(), 1);
    for (const Package::Pair& pair : pairs) {
        list.writeByte(static_cast<std::uint8_t>(pair.stage));
        list.writeCount(static_cast<std::size_t>(pair.texture), 1);
        list.writeCount(static_cast<std::size_t>(pair.sampler), 1);
        list.writeString(pair.name);
    }
    return std::move(list.getBytes());
}

void PackageWriter::writeOutputs(ByteWriter& writer, const Package::Layout& reflected) {
    writer.writeCount(static_cast<std::size_t>(reflected.outputs), 1);
    for (const int size : reflected.workgroupSize) {
        writer.writeCount(static_cast<std::size_t>(size), 2);
    }
}

void PackageWriter::writeMembers(ByteWriter& writer, const std::vector<Package::Member>& members) {
    writer.writeCount(members.size(), 2);
    for (const Package::Member& member : members) {
        writer.writeString(member.name);
        writer.writeString(member.type);
        writer.writeCount(static_cast<std::size_t>(member.count), 4);
        writer.writeCount(static_cast<std::size_t>(member.offset), 4);
        writer.writeCount(static_cast<std::size_t>(member.stride), 4);
        writer.writeByte(member.read ? 1 : 0);
    }
}

std::vector<std::uint8_t> PackageWriter::describeInterface(const Package::Code& code, Package::Kind kind) {
    ByteWriter interface;
    const std::span<const Package::Stage> stages = Package::stagesOf(kind);
    interface.writeCount(stages.size(), 1);
    for (const Package::Stage stage : stages) {
        const Package::Function& function = code.getFunction(stage);
        interface.writeByte(static_cast<std::uint8_t>(stage));
        interface.writeString(function.entry);
        interface.writeString(function.profile);
    }
    writeBindings(interface, code.blocks);
    writeBindings(interface, code.storageBuffers);
    writeBindings(interface, code.textures);
    writeBindings(interface, code.samplers);
    writeBindings(interface, code.images);
    writeBindings(interface, code.tileInputs);
    interface.writeCount(code.blockNames.size(), 1);
    for (const auto& [slot, name] : code.blockNames) {
        interface.writeCount(static_cast<std::size_t>(slot), 1);
        interface.writeString(name);
    }
    return std::move(interface.getBytes());
}

void PackageWriter::writeBindings(ByteWriter& writer, const std::map<int, Package::Binding>& bindings) {
    writer.writeCount(bindings.size(), 1);
    for (const auto& [slot, binding] : bindings) {
        writer.writeCount(static_cast<std::size_t>(slot), 1);
        writer.writeCount(static_cast<std::size_t>(binding.set), 1);
        writer.writeCount(static_cast<std::size_t>(binding.binding), 1);
    }
}

void PackageWriter::save(std::span<const std::uint8_t> package, const std::filesystem::path& path) {
    std::filesystem::path temporary = path;
    temporary += temporarySuffix();
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(package.data()), static_cast<std::streamsize>(package.size()));
        stream.close();
        if (!stream) {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw std::runtime_error(std::format("The package \"{}\" cannot be written.", PathText::of(path)));
        }
    }

    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw std::runtime_error(std::format("The package \"{}\" cannot replace the file at its path, and the system reports \"{}\".", PathText::of(path), error.message()));
    }
}

std::string PackageWriter::temporarySuffix() {
    // Two compilers that write the same package at once each write a temporary file of their own.
    std::random_device device;
    const std::uint64_t value = (static_cast<std::uint64_t>(device()) << 32) | device();
    return std::format(".{:016x}.tmp", value);
}

} // namespace haylen::shaderc
