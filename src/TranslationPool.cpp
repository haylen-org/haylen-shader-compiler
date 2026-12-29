#include "TranslationPool.hpp"

namespace haylen::shaderc {

// A stage is found by the hash of its target, its stage and its version, and compared whole, with its view, only with the stages of the same hash.
std::pair<std::size_t, TranslationPool::Result*> TranslationPool::add(const Stage& stage, std::uint32_t version, const Package::Code& view) {
    const std::size_t found = hash(stage, version, view.target);
    const std::scoped_lock lock(mutex);
    const auto [first, last] = numbers.equal_range(found);
    for (auto entry = first; entry != last; ++entry) {
        const Key& key = keys[entry->second];
        if (key.stage == stage && key.version == version && key.view == view) {
            return {entry->second, nullptr};
        }
    }

    const std::size_t number = keys.size();
    keys.push_back({.stage = stage, .version = version, .view = view});
    numbers.emplace(found, number);
    return {number, &results.emplace_back()};
}

const TranslationPool::Result& TranslationPool::get(std::size_t number) const {
    return results[number];
}

// Mixes the target, the place, the number and the requirements of the stage and the version a word at a time, as FNV-1a mixes bytes.
std::size_t TranslationPool::hash(const Stage& stage, std::uint32_t version, Package::Target target) {
    std::uint64_t value = (kHashOffset ^ static_cast<std::uint64_t>(target)) * kHashPrime;
    value = (value ^ stage.place) * kHashPrime;
    value = (value ^ stage.number) * kHashPrime;
    value = (value ^ stage.requirements) * kHashPrime;
    value = (value ^ version) * kHashPrime;
    return static_cast<std::size_t>(value);
}

} // namespace haylen::shaderc
