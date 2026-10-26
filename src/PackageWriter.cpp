#include "haylen/shaderc/PackageWriter.hpp"

#include <algorithm>
#include <bit>
#include <format>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

#include <zstd.h>

#include "ByteWriter.hpp"
#include "PathText.hpp"

namespace haylen::shaderc {

std::vector<std::uint8_t> PackageWriter::write(const Package& package) {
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

    // Every program holds the code of the same targets in the same order, which the index lists once.
    std::vector<Package::Target> targets;
    for (const Package::Code& code : package.programs.front().targets) {
        targets.push_back(code.target);
    }
    index.writeCount(targets.size(), 1);
    for (const Package::Target target : targets) {
        index.writeByte(static_cast<std::uint8_t>(target));
    }
    for (const Package::Program& program : package.programs) {
        if (!std::ranges::equal(program.targets, targets, {}, &Package::Code::target)) {
            throw std::invalid_argument(std::format("The program \"{}\" holds the code of other targets than the first program of the package.", program.name));
        }
    }

    // The sources split into chunks of consecutive sources of one target, at most `kChunkSources` each, and every chunk holds the code of its sources, each followed by its library.
    std::vector<std::vector<std::uint8_t>> chunks;
    std::vector<Place> places;
    std::size_t inChunk = 0;
    for (std::size_t source = 0; source < package.sources.size(); ++source) {
        const Package::Source& read = package.sources[source];
        if (chunks.empty() || inChunk == kChunkSources || package.sources[source - 1].target != read.target) {
            chunks.emplace_back();
            inChunk = 0;
        }
        std::vector<std::uint8_t>& chunk = chunks.back();
        places.push_back({.chunk = chunks.size() - 1, .offset = chunk.size()});
        chunk.insert(chunk.end(), read.code.begin(), read.code.end());
        chunk.insert(chunk.end(), read.library.begin(), read.library.end());
        ++inChunk;
    }

    std::vector<std::vector<std::uint8_t>> compressed;
    std::size_t offset = 0;
    index.writeCount(chunks.size(), 4);
    for (const std::vector<std::uint8_t>& chunk : chunks) {
        compressed.push_back(compress(chunk));
        index.writeCount(offset, 4);
        index.writeCount(compressed.back().size(), 4);
        index.writeCount(chunk.size(), 4);
        offset += compressed.back().size();
    }

    index.writeCount(package.sources.size(), 4);
    for (std::size_t source = 0; source < package.sources.size(); ++source) {
        index.writeByte(static_cast<std::uint8_t>(package.sources[source].target));
        index.writeCount(places[source].chunk, 4);
        index.writeCount(places[source].offset, 4);
        index.writeCount(package.sources[source].code.size(), 4);
        index.writeCount(package.sources[source].library.size(), 4);
    }

    // The reflections and the interfaces of the codes of the programs are each stored once, in the order the programs first use them.
    std::map<std::vector<std::uint8_t>, std::size_t> layoutPlaces;
    std::vector<std::vector<std::uint8_t>> layouts;
    std::map<std::vector<std::uint8_t>, std::size_t> interfacePlaces;
    std::vector<std::vector<std::uint8_t>> interfaces;
    ByteWriter programs;
    for (const Package::Program& program : package.programs) {
        programs.writeString(program.name);
        programs.writeString(program.program);
        programs.writeLong(program.key);
        for (const Package::Code& code : program.targets) {
            programs.writeCount(static_cast<std::size_t>(code.vertex.source), 4);
            programs.writeCount(static_cast<std::size_t>(code.fragment.source), 4);
            programs.writeCount(place(layoutPlaces, layouts, describeLayout(code.layout)), 4);
            programs.writeCount(place(interfacePlaces, interfaces, describeInterface(code)), 4);
        }
    }

    for (const std::vector<std::vector<std::uint8_t>>* table : {&layouts, &interfaces}) {
        index.writeCount(table->size(), 4);
        for (const std::vector<std::uint8_t>& entry : *table) {
            index.writeBytes(entry);
        }
    }

    index.writeCount(package.programs.size(), 4);
    index.writeBytes(programs.getBytes());

    const std::vector<std::uint8_t> packedIndex = compress(index.getBytes());
    ByteWriter file;
    file.writeBytes({reinterpret_cast<const std::uint8_t*>(Package::kMagic.data()), Package::kMagic.size()});
    file.writeWord(Package::kVersion);
    file.writeCount(packedIndex.size(), 4);
    file.writeCount(index.getBytes().size(), 4);
    file.writeBytes(packedIndex);
    for (const std::vector<std::uint8_t>& chunk : compressed) {
        file.writeBytes(chunk);
    }
    return std::move(file.getBytes());
}

std::vector<std::uint8_t> PackageWriter::compress(std::span<const std::uint8_t> bytes) {
    std::vector<std::uint8_t> packed(ZSTD_compressBound(bytes.size()));
    const std::size_t size = ZSTD_compress(packed.data(), packed.size(), bytes.data(), bytes.size(), kCompressionLevel);
    if (ZSTD_isError(size) != 0) {
        throw std::runtime_error(std::format("The package cannot be compressed, and zstd reports \"{}\".", ZSTD_getErrorName(size)));
    }
    packed.resize(size);
    return packed;
}

std::vector<std::uint8_t> PackageWriter::describeLayout(const Package::Layout& reflected) {
    ByteWriter layout;
    layout.writeCount(reflected.attributes.size(), 1);
    for (const Package::Attribute& attribute : reflected.attributes) {
        layout.writeCount(static_cast<std::size_t>(attribute.location), 1);
        layout.writeString(attribute.name);
        layout.writeString(attribute.type);
    }
    layout.writeCount(reflected.blocks.size(), 1);
    for (const Package::Block& block : reflected.blocks) {
        layout.writeString(block.name);
        layout.writeByte(static_cast<std::uint8_t>(block.stage));
        layout.writeCount(static_cast<std::size_t>(block.slot), 1);
        layout.writeCount(static_cast<std::size_t>(block.size), 4);
        writeMembers(layout, block.members);
    }
    layout.writeCount(reflected.storageBuffers.size(), 1);
    for (const Package::StorageBuffer& buffer : reflected.storageBuffers) {
        layout.writeString(buffer.name);
        layout.writeByte(static_cast<std::uint8_t>(buffer.stage));
        layout.writeCount(static_cast<std::size_t>(buffer.slot), 1);
        layout.writeCount(static_cast<std::size_t>(buffer.size), 4);
        layout.writeCount(static_cast<std::size_t>(buffer.stride), 4);
        writeMembers(layout, buffer.members);
    }
    layout.writeCount(reflected.textures.size(), 1);
    for (const Package::Texture& texture : reflected.textures) {
        layout.writeString(texture.name);
        layout.writeByte(static_cast<std::uint8_t>(texture.stage));
        layout.writeCount(static_cast<std::size_t>(texture.slot), 1);
        layout.writeByte(static_cast<std::uint8_t>(texture.type));
        layout.writeByte(static_cast<std::uint8_t>(texture.sampleType));
    }
    layout.writeCount(reflected.samplers.size(), 1);
    for (const Package::Sampler& sampler : reflected.samplers) {
        layout.writeString(sampler.name);
        layout.writeByte(static_cast<std::uint8_t>(sampler.stage));
        layout.writeCount(static_cast<std::size_t>(sampler.slot), 1);
        layout.writeByte(static_cast<std::uint8_t>(sampler.type));
    }
    layout.writeCount(reflected.pairs.size(), 1);
    for (const Package::Pair& pair : reflected.pairs) {
        layout.writeByte(static_cast<std::uint8_t>(pair.stage));
        layout.writeCount(static_cast<std::size_t>(pair.texture), 1);
        layout.writeCount(static_cast<std::size_t>(pair.sampler), 1);
        layout.writeString(pair.name);
    }
    layout.writeCount(static_cast<std::size_t>(reflected.outputs), 1);
    return std::move(layout.getBytes());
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

std::vector<std::uint8_t> PackageWriter::describeInterface(const Package::Code& code) {
    ByteWriter interface;
    for (const Package::Function* function : {&code.vertex, &code.fragment}) {
        interface.writeString(function->entry);
        interface.writeString(function->profile);
    }
    writeBindings(interface, code.blocks);
    writeBindings(interface, code.storageBuffers);
    writeBindings(interface, code.textures);
    writeBindings(interface, code.samplers);
    interface.writeCount(code.blockNames.size(), 1);
    for (const auto& [slot, name] : code.blockNames) {
        interface.writeCount(static_cast<std::size_t>(slot), 1);
        interface.writeString(name);
    }
    return std::move(interface.getBytes());
}

// Returns the number of an entry in its table, adding it when the table lacks it.
std::size_t PackageWriter::place(std::map<std::vector<std::uint8_t>, std::size_t>& places, std::vector<std::vector<std::uint8_t>>& table, std::vector<std::uint8_t> entry) {
    const auto [found, added] = places.try_emplace(entry, table.size());
    if (added) {
        table.push_back(std::move(entry));
    }
    return found->second;
}

void PackageWriter::writeBindings(ByteWriter& writer, const std::map<int, Package::Binding>& bindings) {
    writer.writeCount(bindings.size(), 1);
    for (const auto& [slot, binding] : bindings) {
        writer.writeCount(static_cast<std::size_t>(slot), 1);
        writer.writeCount(static_cast<std::size_t>(binding.set), 1);
        writer.writeCount(static_cast<std::size_t>(binding.binding), 1);
    }
}

void PackageWriter::save(const Package& package, const std::filesystem::path& path) {
    const std::vector<std::uint8_t> bytes = write(package);
    std::filesystem::path temporary = path;
    temporary += temporarySuffix();
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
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
