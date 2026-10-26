#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Keeps each distinct reflection of a compilation once, since the variants of a source and its targets share most of their reflections, so a package of many variants never holds the same reflection twice in memory.
class LayoutPool {
  public:
    // Returns the reflection that equals the layout, which the pool keeps when no thread added an equal one before.
    [[nodiscard]] std::shared_ptr<const Package::Layout> add(Package::Layout layout);

  private:
    // A reflection with the bytes that tell it apart.
    struct Entry {
        std::vector<std::uint8_t> bytes;
        std::shared_ptr<const Package::Layout> layout;
    };

    std::mutex mutex;
    std::unordered_multimap<std::size_t, Entry> layouts;
};

} // namespace haylen::shaderc
