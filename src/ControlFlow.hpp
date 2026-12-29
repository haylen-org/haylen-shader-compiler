#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace haylen::shaderc {

// The blocks of a function with the ways between them, which tells the branches that decide whether each block runs.
class ControlFlow {
  public:
    // Takes the blocks that each block goes on to, none for a block that leaves the function.
    explicit ControlFlow(std::vector<std::vector<std::uint32_t>> ways);

    // The blocks whose branches decide whether each block runs: a branch decides over the blocks that one of its ways runs and another may skip.
    [[nodiscard]] std::vector<std::vector<std::uint32_t>> findControllers() const;

  private:
    static constexpr std::uint32_t kNone = 0xFFFFFFFF;

    std::vector<std::vector<std::uint32_t>> successors;
    std::vector<std::vector<std::uint32_t>> predecessors;
    std::uint32_t end = 0;

    void connect(std::uint32_t from, std::uint32_t to);
    void reach(std::uint32_t block, std::vector<bool>& reached) const;
    [[nodiscard]] std::vector<std::uint32_t> orderFromEnd() const;
    [[nodiscard]] std::vector<std::uint32_t> findPostDominators() const;
};

} // namespace haylen::shaderc
