#include "StageCache.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

#include <zstd.h>

#include "ByteReader.hpp"
#include "ByteWriter.hpp"
#include "PathText.hpp"
#include "SourceDigest.hpp"
#include "ToolProcess.hpp"

namespace haylen::shaderc {

StageCache::StageCache(std::optional<std::filesystem::path> kept) : StageCache(std::move(kept), SourceDigest::kValue) {}

StageCache::StageCache(std::optional<std::filesystem::path> kept, std::string_view compilerDigest) : folder(std::move(kept)), digest(compilerDigest) {
    if (!folder) {
        return;
    }

    std::error_code failure;
    std::filesystem::create_directories(*folder, failure);
    if (failure) {
        throw std::runtime_error(std::format("The cache folder \"{}\" cannot be created: {}.", PathText::of(*folder), failure.message()));
    }
}

StageCache::Bytes StageCache::take(Step step, std::span<const std::uint8_t> inputs, const std::function<Bytes()>& make) const {
    if (std::optional<Bytes> kept = find(step, inputs)) {
        return std::move(*kept);
    }
    Bytes result = make();
    keep(step, inputs, result);
    return result;
}

std::optional<StageCache::Bytes> StageCache::find(Step step, std::span<const std::uint8_t> inputs) const {
    if (!folder) {
        return std::nullopt;
    }
    const Bytes key = describe(step, inputs);
    const std::uint64_t hash = findHash(key);
    std::optional<Bytes> result = read(findPath(hash), key);
    if (result) {
        noteUse(hash);
    }
    return result;
}

void StageCache::keep(Step step, std::span<const std::uint8_t> inputs, const Bytes& result) const {
    if (folder) {
        const Bytes key = describe(step, inputs);
        const std::uint64_t hash = findHash(key);
        write(findPath(hash), key, result);
        noteUse(hash);
    }
}

// An entry that is gone meanwhile stays gone, and the compilation that needs it makes it again.
std::optional<StageCache::Bytes> StageCache::findPackage(std::span<const std::uint8_t> inputs) const {
    const std::optional<Bytes> kept = find(Step::Package, inputs);
    if (!kept) {
        return std::nullopt;
    }

    ByteReader reader(*kept);
    const std::uint32_t parts = reader.readWord();
    for (std::uint32_t part = 0; part < parts; ++part) {
        markUsed(findPath(reader.readLong()));
    }
    const std::span<const std::uint8_t> package = reader.readRest();
    return Bytes(package.begin(), package.end());
}

void StageCache::keepPackage(std::span<const std::uint8_t> inputs, const Bytes& package) const {
    ByteWriter entry;
    {
        const std::scoped_lock lock(usedEntriesMutex);
        entry.writeCount(usedEntries.size(), 4);
        for (const std::uint64_t hash : usedEntries) {
            entry.writeLong(hash);
        }
    }
    entry.writeBytes(package);
    keep(Step::Package, inputs, entry.getBytes());
}

void StageCache::noteUse(std::uint64_t hash) const {
    const std::scoped_lock lock(usedEntriesMutex);
    usedEntries.insert(hash);
}

std::uintmax_t StageCache::shrink(std::uintmax_t size) const {
    if (!folder) {
        return 0;
    }

    // Another compilation may remove an entry while this one lists it, which then takes no room.
    std::vector<Entry> entries;
    std::uintmax_t total = 0;
    std::error_code gone;
    for (std::filesystem::recursive_directory_iterator file(*folder, gone); !gone && file != std::filesystem::recursive_directory_iterator(); file.increment(gone)) {
        std::error_code missing;
        const std::uintmax_t bytes = file->file_size(missing);
        const std::filesystem::file_time_type used = file->last_write_time(missing);
        if (!missing && file->is_regular_file(missing)) {
            entries.push_back({.used = used, .size = bytes, .path = file->path()});
            total += bytes;
        }
    }
    if (total <= size) {
        return total;
    }

    // The folder goes down to four fifths of its size, so the next compilations do not remove entries one by one.
    const std::filesystem::file_time_type oldest = std::filesystem::file_time_type::clock::now() - kKeptTime;
    std::ranges::sort(entries, {}, &Entry::used);
    for (const Entry& entry : entries) {
        if (total <= size / 5 * 4 || entry.used >= oldest) {
            break;
        }
        std::filesystem::remove(entry.path, gone);
        total -= entry.size;
    }
    return total;
}

// The key of an entry: the digest of the sources of the compiler, the step and its inputs.
StageCache::Bytes StageCache::describe(Step step, std::span<const std::uint8_t> inputs) const {
    ByteWriter key;
    key.writeString(digest);
    key.writeByte(static_cast<std::uint8_t>(step));
    key.writeLong(inputs.size());
    key.writeBytes(inputs);
    return std::move(key.getBytes());
}

// The hash of a key, which FNV-1a takes a word at a time.
std::uint64_t StageCache::findHash(const Bytes& key) {
    std::uint64_t hash = kHashOffset;
    for (std::size_t place = 0; place < key.size(); place += sizeof(std::uint64_t)) {
        std::uint64_t word = 0;
        std::memcpy(&word, key.data() + place, std::min(sizeof(word), key.size() - place));
        hash = (hash ^ word) * kHashPrime;
        hash ^= hash >> 32U;
    }
    return hash;
}

// An entry is named by the hash of its key, in one of 256 folders.
std::filesystem::path StageCache::findPath(std::uint64_t hash) const {
    const std::string name = std::format("{:016x}", hash);
    return *folder / name.substr(0, 2) / name.substr(2);
}

// An entry that another key took, that no compilation wrote yet or that is damaged holds nothing, so the step runs again and its result replaces the entry. An entry that is used takes the time of its use, which `shrink` reads.
std::optional<StageCache::Bytes> StageCache::read(const std::filesystem::path& path, const Bytes& key) {
    const std::string packed = ToolProcess::readFile(path);
    std::optional<Bytes> plain = unpack(packed);
    if (!plain || plain->size() < key.size() || !std::ranges::equal(key, std::span(*plain).first(key.size()))) {
        return std::nullopt;
    }

    markUsed(path);
    plain->erase(plain->begin(), plain->begin() + static_cast<std::ptrdiff_t>(key.size()));
    return plain;
}

void StageCache::markUsed(const std::filesystem::path& path) {
    std::error_code gone;
    std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), gone);
}

// An entry is written in its place. Another compilation that reads it before it is whole finds nothing in it, and one that writes it at once writes the same bytes.
void StageCache::write(const std::filesystem::path& path, const Bytes& key, const Bytes& result) {
    Bytes plain = key;
    plain.insert(plain.end(), result.begin(), result.end());
    const Bytes packed = pack(plain);

    std::error_code failure;
    std::filesystem::create_directories(path.parent_path(), failure);
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(reinterpret_cast<const char*>(packed.data()), static_cast<std::streamsize>(packed.size()));
    stream.close();
    if (!stream) {
        throw std::runtime_error(std::format("The cache entry \"{}\" cannot be written. Check that its disk has room and that its folder can be written.", PathText::of(path)));
    }
}

// The frame carries a checksum of its bytes, so a file that is not whole, such as one that a stopped machine left, never reads as an entry.
StageCache::Bytes StageCache::pack(const Bytes& plain) {
    const std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> context(ZSTD_createCCtx(), &ZSTD_freeCCtx);
    if (!context) {
        throw std::runtime_error("A cache entry cannot be compressed, since zstd has no memory for it.");
    }
    ZSTD_CCtx_setParameter(context.get(), ZSTD_c_compressionLevel, kCompressionLevel);
    ZSTD_CCtx_setParameter(context.get(), ZSTD_c_checksumFlag, 1);
    Bytes packed(ZSTD_compressBound(plain.size()));
    const std::size_t size = ZSTD_compress2(context.get(), packed.data(), packed.size(), plain.data(), plain.size());
    if (ZSTD_isError(size) != 0) {
        throw std::runtime_error(std::format("A cache entry cannot be compressed, and zstd reports \"{}\".", ZSTD_getErrorName(size)));
    }
    packed.resize(size);
    return packed;
}

std::optional<StageCache::Bytes> StageCache::unpack(const std::string& packed) {
    const unsigned long long size = ZSTD_getFrameContentSize(packed.data(), packed.size());
    if (size == ZSTD_CONTENTSIZE_UNKNOWN || size == ZSTD_CONTENTSIZE_ERROR) {
        return std::nullopt;
    }
    const std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> context(ZSTD_createDCtx(), &ZSTD_freeDCtx);
    if (!context) {
        throw std::runtime_error("A cache entry cannot be read, since zstd has no memory for it.");
    }

    Bytes plain;
    plain.reserve(static_cast<std::size_t>(std::min<unsigned long long>(size, packed.size() * kExpectedRatio)));
    Bytes part(ZSTD_DStreamOutSize());
    ZSTD_inBuffer input{.src = packed.data(), .size = packed.size(), .pos = 0};
    std::size_t left = 1;
    while (left != 0) {
        ZSTD_outBuffer output{.dst = part.data(), .size = part.size(), .pos = 0};
        const std::size_t before = input.pos;
        left = ZSTD_decompressStream(context.get(), &output, &input);
        // A file that ends early gives no more bytes while its frame still waits for them.
        if (ZSTD_isError(left) != 0 || (left != 0 && input.pos == before && output.pos == 0)) {
            return std::nullopt;
        }
        plain.insert(plain.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(output.pos));
    }
    if (input.pos != input.size) {
        return std::nullopt;
    }
    return plain;
}

} // namespace haylen::shaderc
