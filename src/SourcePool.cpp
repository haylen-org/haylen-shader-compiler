#include "SourcePool.hpp"

namespace haylen::shaderc {

// The codes of the variants share long beginnings, so the pool finds a code by its hash, which each thread takes with its compression before it waits for the others, and compares the whole code only with the codes of the same hash.
std::size_t SourcePool::add(std::string_view text, int group) {
    PackedCode code(text);
    const std::pair<int, std::size_t> key(group, code.hash());
    const std::scoped_lock lock(mutex);
    const auto [first, last] = indices.equal_range(key);
    for (auto entry = first; entry != last; ++entry) {
        if (codes[entry->second] == code) {
            return entry->second;
        }
    }

    const std::size_t index = codes.size();
    codes.push_back(std::move(code));
    indices.emplace(key, index);
    return index;
}

std::deque<PackedCode> SourcePool::release() {
    const std::scoped_lock lock(mutex);
    indices.clear();
    return std::exchange(codes, {});
}

} // namespace haylen::shaderc
