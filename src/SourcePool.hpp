#pragma once

#include <cstddef>
#include <deque>
#include <map>
#include <mutex>
#include <string_view>
#include <utility>

#include "haylen/shaderc/PackedCode.hpp"

namespace haylen::shaderc {

// Keeps each distinct stage code of a compilation once while the translations of its programs finish on several threads, so a package of many variants never holds the same code twice in memory, and holds each one compressed. A code is distinct within its group, such as the targets of Metal, which share their codes, and each target of its own.
class SourcePool {
  public:
    // Keeps the code unless its group holds it already, and returns the number of the code in the pool, which depends on the order the threads finish in.
    [[nodiscard]] std::size_t add(std::string_view text, int group);

    // Hands over every code by its number once the translations finished, and leaves the pool empty.
    [[nodiscard]] std::deque<PackedCode> release();

  private:
    std::mutex mutex;
    std::deque<PackedCode> codes;
    std::multimap<std::pair<int, std::size_t>, std::size_t> indices;
};

} // namespace haylen::shaderc
