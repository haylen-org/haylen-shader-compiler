#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <vector>

#include "ReadFinder.hpp"
#include "SpirvLines.hpp"
#include "haylen/shaderc/PackedCode.hpp"

namespace haylen::shaderc {

// Keeps each distinct stage of a compilation once, since the variants of a source share most of their stages, such as the fragment stage of variants that differ only in how their vertices move. A stage is distinct by its SPIR-V and the places of its lines, which the pool keeps compressed.
class StagePool {
  public:
    // The SPIR-V of a stage, whose lines are the numbers of its places from 1 on.
    struct Code {
        std::vector<std::uint32_t> words;
        std::vector<SpirvLines::Place> places;
    };

    // Returns the number of the distinct stage of the code, which the pool keeps with its reads when no thread added it before.
    [[nodiscard]] std::size_t add(const Code& code, ReadFinder::Reads reads);

    // The code and the reads of a distinct stage, once every thread that adds stages finished.
    [[nodiscard]] Code getCode(std::size_t stage) const;
    [[nodiscard]] const ReadFinder::Reads& getReads(std::size_t stage) const;

  private:
    struct Entry {
        PackedCode words;
        PackedCode places;
        ReadFinder::Reads reads;
    };

    std::mutex mutex;
    std::multimap<std::size_t, std::size_t> numbers;
    std::deque<Entry> entries;

    template <typename Item> [[nodiscard]] static PackedCode pack(const std::vector<Item>& items);
    template <typename Item> [[nodiscard]] static std::vector<Item> unpack(const PackedCode& packed);
};

} // namespace haylen::shaderc
