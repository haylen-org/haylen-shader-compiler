#include "StagePool.hpp"

#include <cstring>
#include <string>
#include <string_view>
#include <utility>

namespace haylen::shaderc {

// The codes of the stages share long beginnings, so a stage is found by the hash of its code, which each thread takes before it waits for the others, and compared whole only with the stages of the same hash.
std::size_t StagePool::add(const Code& code, ReadFinder::Reads reads) {
    Entry added{.words = pack(code.words), .places = pack(code.places), .reads = std::move(reads)};
    const std::size_t hash = added.words.hash() ^ (added.places.hash() << 1U);
    const std::scoped_lock lock(mutex);
    const auto [first, last] = numbers.equal_range(hash);
    for (auto entry = first; entry != last; ++entry) {
        const Entry& kept = entries[entry->second];
        if (kept.words == added.words && kept.places == added.places) {
            return entry->second;
        }
    }

    const std::size_t number = entries.size();
    entries.push_back(std::move(added));
    numbers.emplace(hash, number);
    return number;
}

StagePool::Code StagePool::getCode(std::size_t stage) const {
    const Entry& entry = entries[stage];
    return {.words = unpack<std::uint32_t>(entry.words), .places = unpack<SpirvLines::Place>(entry.places)};
}

const ReadFinder::Reads& StagePool::getReads(std::size_t stage) const {
    return entries[stage].reads;
}

template <typename Item> PackedCode StagePool::pack(const std::vector<Item>& items) {
    return PackedCode(std::string_view(reinterpret_cast<const char*>(items.data()), items.size() * sizeof(Item)));
}

template <typename Item> std::vector<Item> StagePool::unpack(const PackedCode& packed) {
    const std::string bytes = packed.read();
    std::vector<Item> items(bytes.size() / sizeof(Item));
    std::memcpy(items.data(), bytes.data(), bytes.size());
    return items;
}

} // namespace haylen::shaderc
