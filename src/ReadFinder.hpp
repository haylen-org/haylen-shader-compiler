#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "SpirvGraph.hpp"

namespace haylen::shaderc {

// Finds the members of the uniform blocks and of the storage buffers that a stage uses: those whose values reach an output, a buffer, an image or the end of an invocation, through any variable, structure, function and branch. It walks back from what the stage writes to the values that decide it, one component at a time, so a member that a stage only copies into a field that nothing reads stays out.
//
// The same walk finds the inputs of a stage that count, over the outputs that the next stage uses.
//
// It never tells apart the values that a variable holds one after the other, computes no values and hands a function the arguments of every call that counts, so a member may count as used where another value replaces what came from it or a constant hides it, such as a factor of zero. It never leaves out a member that the stage uses.
class ReadFinder {
  public:
    // The members that a stage uses, by whether their buffer is a storage buffer and by its binding.
    struct Reads {
        std::map<std::pair<bool, int>, std::set<std::uint32_t>> members;

        friend bool operator==(const Reads&, const Reads&) = default;
    };

    // The components of the inputs or of the outputs of a stage by their locations.
    using Locations = std::map<int, std::set<std::uint32_t>>;

    // Returns the members that the stage of the SPIR-V that glslang wrote uses.
    [[nodiscard]] static Reads find(std::span<const std::uint32_t> words);

    // Returns the inputs that decide what the stage writes. A vertex stage names the outputs that its fragment stage uses, and what only its other outputs with a location take stays out, while without `used` every output counts.
    [[nodiscard]] static Locations findInputs(std::span<const std::uint32_t> words, const Locations* used = nullptr);

  private:
    // What the walk reaches: a component of a value, a component of a variable or of what a pointer parameter points to, a component that a function writes through a pointer parameter, a block that runs, a call that runs, and a function whose every call runs.
    enum class Kind { Value, Memory, Written, Block, Call, Function };

    static constexpr std::size_t kKinds = 6;

    struct Step {
        Kind kind = Kind::Value;
        std::uint32_t id = 0;
        std::uint32_t leaf = 0;
    };

    // A pointer that a call hands to a parameter of the function it calls.
    struct Pass {
        std::uint32_t call = 0;
        std::uint32_t parameter = 0;
        const SpirvGraph::Pointer* pointer = nullptr;
    };

    explicit ReadFinder(std::span<const std::uint32_t> words);

    SpirvGraph graph;
    std::vector<bool> runs;
    std::vector<std::vector<std::uint32_t>> calls;
    std::map<std::uint32_t, std::vector<std::uint32_t>> stores;
    std::map<std::uint32_t, std::vector<Pass>> passes;
    std::map<std::uint32_t, std::vector<bool>> writes;
    std::array<std::vector<std::size_t>, kKinds> firsts;
    std::vector<bool> needed;
    std::vector<Step> open;
    Reads reads;
    Locations inputs;
    const Locations* usedOutputs = nullptr;

    void walk();
    void numberSteps();
    void findRunning();
    void collect();
    void findWrites();
    void needEffects();

    void need(Kind kind, std::uint32_t id, std::uint32_t leaf = 0);
    [[nodiscard]] bool isNeeded(Kind kind, std::uint32_t id, std::uint32_t leaf = 0) const;
    void needWhole(std::uint32_t id);
    void needOperands(const SpirvGraph::Instruction& instruction);
    void needPointer(const SpirvGraph::Pointer& pointer, std::uint32_t leaf);
    void needStore(std::uint32_t store, std::uint32_t leaf);
    void needWritten(const Pass& pass, std::uint32_t root, std::uint32_t leaf);
    void needArgument(std::uint32_t call, std::uint32_t parameter, std::uint32_t leaf);

    void follow(const Step& step);
    void followValue(std::uint32_t id, std::uint32_t leaf);
    void followComposite(const SpirvGraph::Instruction& instruction, std::uint32_t leaf);
    void followMemory(std::uint32_t root, std::uint32_t leaf);
    void followStores(std::uint32_t root, std::uint32_t leaf);
    void followParameter(std::uint32_t parameter, std::uint32_t leaf);
    void followCall(std::uint32_t call);
    void addRead(std::uint32_t root, std::uint32_t leaf);

    [[nodiscard]] bool isEffect(std::uint32_t root, std::uint32_t leaf) const;
    [[nodiscard]] bool isRunning(const SpirvGraph::Instruction& instruction) const;
    [[nodiscard]] bool isPrivate(std::uint32_t root) const;
    [[nodiscard]] bool isParameter(std::uint32_t root) const;
    [[nodiscard]] static bool keepsComponents(const SpirvGraph::Instruction& instruction) noexcept;
};

} // namespace haylen::shaderc
