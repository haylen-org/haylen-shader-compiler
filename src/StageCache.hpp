#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace haylen::shaderc {

// Keeps the results of the slow steps of a compilation in a folder that many compilations share, so a change of a source makes again only the stages that it reaches. Every entry is found by everything that decides its result, the bytes that the step reads and the digest of the sources of this compiler, and holds those bytes whole, so an entry never answers for other bytes and never needs a time to tell whether it still holds.
class StageCache {
  public:
    using Bytes = std::vector<std::uint8_t>;

    // What an entry holds: the declarations of a stage, its SPIR-V with its reflection and the members it reads, its translation for a target, its DXIL, its Metal library, the bytecode of its HLSL, or a whole package.
    enum class Step : std::uint8_t { Declarations, Stage, Translation, Dxil, MetalLibrary, HlslBytecode, Package };

    // Without a folder the cache keeps nothing and every step runs. Throws `std::runtime_error` when the folder cannot be created.
    explicit StageCache(std::optional<std::filesystem::path> kept);

    // The digest tells the compiler that writes the entries from every other one.
    StageCache(std::optional<std::filesystem::path> kept, std::string_view compilerDigest);

    // Returns the result that the cache keeps for the inputs of a step, or makes and keeps it. Threads and other compilations use the folder at once. Throws what the step throws, and `std::runtime_error` when an entry cannot be written.
    [[nodiscard]] Bytes take(Step step, std::span<const std::uint8_t> inputs, const std::function<Bytes()>& make) const;

    // Returns the result that the cache keeps for the inputs of a step, or nothing.
    [[nodiscard]] std::optional<Bytes> find(Step step, std::span<const std::uint8_t> inputs) const;

    // Keeps the result of a step for its inputs. Throws `std::runtime_error` when the entry cannot be written.
    void keep(Step step, std::span<const std::uint8_t> inputs, const Bytes& result) const;

    // Returns the package that the cache keeps for its inputs, or nothing. The entries that the package was made from take the time of its use with it, so they stay as long as the package and the next change of its source finds them.
    [[nodiscard]] std::optional<Bytes> findPackage(std::span<const std::uint8_t> inputs) const;

    // Keeps a package for its inputs, with the names of the entries that this cache found or kept so far, which the package was made from. Throws `std::runtime_error` when the entry cannot be written.
    void keepPackage(std::span<const std::uint8_t> inputs, const Bytes& package) const;

    // Removes the entries that no compilation used for the longest time once the folder holds more than the size given, and returns the bytes that it still holds. An entry that was used within the last day stays, so compilations at the same time never remove the entries of each other, and the folder holds more than the size while those alone take more.
    [[nodiscard]] std::uintmax_t shrink(std::uintmax_t size) const;

  private:
    static constexpr int kCompressionLevel = 1;
    static constexpr std::chrono::hours kKeptTime{24};
    static constexpr std::uint64_t kHashOffset = 14695981039346656037ULL;
    static constexpr std::uint64_t kHashPrime = 1099511628211ULL;

    // How many times the bytes of its file an entry gets room for before it is read. A larger entry finds its room as its bytes come, so a damaged file never takes the memory that it claims.
    static constexpr std::size_t kExpectedRatio = 16;

    struct Entry {
        std::filesystem::file_time_type used;
        std::uintmax_t size = 0;
        std::filesystem::path path;
    };

    std::optional<std::filesystem::path> folder;
    std::string digest;

    // The hashes that name the entries which this cache found or kept, by any thread.
    mutable std::mutex usedEntriesMutex;
    mutable std::set<std::uint64_t> usedEntries;

    void noteUse(std::uint64_t hash) const;
    [[nodiscard]] Bytes describe(Step step, std::span<const std::uint8_t> inputs) const;
    [[nodiscard]] static std::uint64_t findHash(const Bytes& key);
    [[nodiscard]] std::filesystem::path findPath(std::uint64_t hash) const;
    static void markUsed(const std::filesystem::path& path);
    [[nodiscard]] static std::optional<Bytes> read(const std::filesystem::path& path, const Bytes& key);
    static void write(const std::filesystem::path& path, const Bytes& key, const Bytes& result);
    [[nodiscard]] static Bytes pack(const Bytes& plain);
    [[nodiscard]] static std::optional<Bytes> unpack(const std::string& packed);
};

} // namespace haylen::shaderc
