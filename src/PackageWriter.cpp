#include "haylen/shaderc/PackageWriter.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>

#include <zstd.h>

#include "ByteWriter.hpp"
#include "PathText.hpp"

namespace haylen::shaderc {

std::vector<std::uint8_t> PackageWriter::write(const Package& package) {
    if (package.programs.empty()) {
        throw std::invalid_argument("A package holds at least one program.");
    }

    // The sources split into chunks of consecutive sources of one target, at most `kChunkSources` each, and every chunk holds the code of its sources, each followed by its library.
    std::vector<std::vector<std::uint8_t>> chunks;
    std::vector<Place> places;
    std::size_t inChunk = 0;
    for (std::size_t index = 0; index < package.sources.size(); ++index) {
        const Package::Source& source = package.sources[index];
        if (chunks.empty() || inChunk == kChunkSources || package.sources[index - 1].target != source.target) {
            chunks.emplace_back();
            inChunk = 0;
        }
        std::vector<std::uint8_t>& chunk = chunks.back();
        places.push_back({.chunk = chunks.size() - 1, .offset = chunk.size()});
        chunk.insert(chunk.end(), source.code.begin(), source.code.end());
        chunk.insert(chunk.end(), source.library.begin(), source.library.end());
        ++inChunk;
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

    index.writeCount(package.programs.size(), 4);
    for (const Package::Program& program : package.programs) {
        writeProgram(index, program);
    }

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

void PackageWriter::writeProgram(ByteWriter& index, const Package::Program& program) {
    index.writeString(program.name);
    index.writeString(program.program);
    index.writeLong(program.key);

    index.writeCount(program.attributes.size(), 1);
    for (const Package::Attribute& attribute : program.attributes) {
        index.writeCount(static_cast<std::size_t>(attribute.location), 1);
        index.writeString(attribute.name);
        index.writeString(attribute.type);
    }
    index.writeCount(program.blocks.size(), 1);
    for (const Package::Block& block : program.blocks) {
        index.writeString(block.name);
        index.writeByte(static_cast<std::uint8_t>(block.stage));
        index.writeCount(static_cast<std::size_t>(block.slot), 1);
        index.writeCount(static_cast<std::size_t>(block.size), 4);
        index.writeCount(block.members.size(), 2);
        for (const Package::Member& member : block.members) {
            index.writeString(member.name);
            index.writeString(member.type);
            index.writeCount(static_cast<std::size_t>(member.count), 4);
            index.writeCount(static_cast<std::size_t>(member.offset), 4);
        }
    }
    index.writeCount(program.textures.size(), 1);
    for (const Package::Texture& texture : program.textures) {
        index.writeString(texture.name);
        index.writeByte(static_cast<std::uint8_t>(texture.stage));
        index.writeCount(static_cast<std::size_t>(texture.slot), 1);
        index.writeByte(static_cast<std::uint8_t>(texture.type));
        index.writeByte(static_cast<std::uint8_t>(texture.sampleType));
    }
    index.writeCount(program.samplers.size(), 1);
    for (const Package::Sampler& sampler : program.samplers) {
        index.writeString(sampler.name);
        index.writeByte(static_cast<std::uint8_t>(sampler.stage));
        index.writeCount(static_cast<std::size_t>(sampler.slot), 1);
        index.writeByte(static_cast<std::uint8_t>(sampler.type));
    }
    index.writeCount(program.pairs.size(), 1);
    for (const Package::Pair& pair : program.pairs) {
        index.writeByte(static_cast<std::uint8_t>(pair.stage));
        index.writeCount(static_cast<std::size_t>(pair.texture), 1);
        index.writeCount(static_cast<std::size_t>(pair.sampler), 1);
        index.writeString(pair.name);
    }
    index.writeCount(static_cast<std::size_t>(program.outputs), 1);

    for (const Package::Code& code : program.targets) {
        for (const Package::Function* function : {&code.vertex, &code.fragment}) {
            index.writeCount(static_cast<std::size_t>(function->source), 4);
            index.writeString(function->entry);
            index.writeString(function->profile);
        }
        writeBindings(index, code.blocks);
        writeBindings(index, code.textures);
        writeBindings(index, code.samplers);
        index.writeCount(code.blockNames.size(), 1);
        for (const auto& [slot, name] : code.blockNames) {
            index.writeCount(static_cast<std::size_t>(slot), 1);
            index.writeString(name);
        }
    }
}

void PackageWriter::writeBindings(ByteWriter& index, const std::map<int, Package::Binding>& bindings) {
    index.writeCount(bindings.size(), 1);
    for (const auto& [slot, binding] : bindings) {
        index.writeCount(static_cast<std::size_t>(slot), 1);
        index.writeCount(static_cast<std::size_t>(binding.set), 1);
        index.writeCount(static_cast<std::size_t>(binding.binding), 1);
    }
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
