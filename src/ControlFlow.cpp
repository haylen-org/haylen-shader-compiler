#include "ControlFlow.hpp"

#include <algorithm>
#include <utility>

namespace haylen::shaderc {

// Every block that leaves the function goes on to one end after the blocks, and so does a loop that nothing leaves, so every block reaches the end.
ControlFlow::ControlFlow(std::vector<std::vector<std::uint32_t>> ways) : end(static_cast<std::uint32_t>(ways.size())) {
    successors.resize(ways.size() + 1);
    predecessors.resize(ways.size() + 1);
    for (std::uint32_t block = 0; block < end; ++block) {
        for (const std::uint32_t next : ways[block]) {
            connect(block, next);
        }
        if (ways[block].empty()) {
            connect(block, end);
        }
    }

    std::vector<bool> reached(ways.size() + 1, false);
    reach(end, reached);
    for (std::uint32_t block = end; block-- > 0;) {
        if (!reached[block]) {
            connect(block, end);
            reach(block, reached);
        }
    }
}

// The blocks from each way of a branch up to the first block that all of its ways run, its closest post dominator, run only when the branch takes that way.
std::vector<std::vector<std::uint32_t>> ControlFlow::findControllers() const {
    const std::vector<std::uint32_t> dominators = findPostDominators();
    std::vector<std::vector<std::uint32_t>> controllers(end);
    for (std::uint32_t branch = 0; branch < end; ++branch) {
        if (successors[branch].size() < 2) {
            continue;
        }
        for (const std::uint32_t way : successors[branch]) {
            for (std::uint32_t block = way; block != dominators[branch]; block = dominators[block]) {
                if (std::ranges::find(controllers[block], branch) == controllers[block].end()) {
                    controllers[block].push_back(branch);
                }
            }
        }
    }
    return controllers;
}

void ControlFlow::connect(std::uint32_t from, std::uint32_t to) {
    successors[from].push_back(to);
    predecessors[to].push_back(from);
}

void ControlFlow::reach(std::uint32_t block, std::vector<bool>& reached) const {
    std::vector<std::uint32_t> open = {block};
    reached[block] = true;
    while (!open.empty()) {
        const std::uint32_t current = open.back();
        open.pop_back();
        for (const std::uint32_t previous : predecessors[current]) {
            if (!reached[previous]) {
                reached[previous] = true;
                open.push_back(previous);
            }
        }
    }
}

// The blocks in the order that a walk back from the end finishes them, so the end comes last and every block comes before the block that the walk came to it from.
std::vector<std::uint32_t> ControlFlow::orderFromEnd() const {
    std::vector<std::uint32_t> order;
    std::vector<bool> visited(successors.size(), false);
    std::vector<std::pair<std::uint32_t, std::size_t>> path = {{end, 0}};
    visited[end] = true;
    while (!path.empty()) {
        auto& [block, next] = path.back();
        if (next == predecessors[block].size()) {
            order.push_back(block);
            path.pop_back();
            continue;
        }

        const std::uint32_t previous = predecessors[block][next++];
        if (!visited[previous]) {
            visited[previous] = true;
            path.emplace_back(previous, 0);
        }
    }
    return order;
}

// Walks the blocks from the end until no closest post dominator changes, each one the closest block that every way out of a block runs.
std::vector<std::uint32_t> ControlFlow::findPostDominators() const {
    const std::vector<std::uint32_t> order = orderFromEnd();
    std::vector<std::uint32_t> places(successors.size());
    for (std::uint32_t place = 0; place < order.size(); ++place) {
        places[order[place]] = place;
    }

    std::vector<std::uint32_t> dominators(successors.size(), kNone);
    dominators[end] = end;
    bool changed = true;
    while (changed) {
        changed = false;
        for (std::size_t place = order.size() - 1; place-- > 0;) {
            const std::uint32_t block = order[place];
            std::uint32_t common = kNone;
            for (std::uint32_t other : successors[block]) {
                if (dominators[other] == kNone) {
                    continue;
                }
                while (common != kNone && common != other) {
                    if (places[common] < places[other]) {
                        common = dominators[common];
                    } else {
                        other = dominators[other];
                    }
                }
                common = other;
            }
            changed = changed || dominators[block] != common;
            dominators[block] = common;
        }
    }
    return dominators;
}

} // namespace haylen::shaderc
