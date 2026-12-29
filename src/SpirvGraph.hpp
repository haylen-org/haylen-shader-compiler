#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace haylen::shaderc {

// The instructions of a SPIR-V module by their ids, their functions and their blocks, with the values that each type is made of, the place that each pointer points to and the branches that decide whether each block runs.
//
// A type counts its leaves: every scalar of a scalar or a vector, those of every member of a structure, and those of one element of an array or one column of a matrix, whose elements share them.
class SpirvGraph {
  public:
    static constexpr std::uint32_t kNone = 0xFFFFFFFF;

    struct Type {
        std::uint32_t opcode = 0;
        std::uint32_t leaves = 1;
        std::uint32_t storage = 0;
        std::vector<std::uint32_t> parts;
    };

    // An instruction with its words, its ids besides its type and its result, and the block that holds it.
    struct Instruction {
        std::uint32_t opcode = 0;
        std::uint32_t type = 0;
        std::uint32_t result = 0;
        std::uint32_t block = kNone;
        std::span<const std::uint32_t> words;
        std::uint32_t firstId = 0;
        std::uint32_t idCount = 0;
    };

    // The leaves of a variable or of a pointer parameter that a pointer points to, and the indices that find them at run time. A pointer to a component that an index picks points to every component, which all give the one value that it reads.
    struct Pointer {
        std::uint32_t root = 0;
        std::uint32_t first = 0;
        std::uint32_t count = 0;
        bool picked = false;
        std::vector<std::uint32_t> indices;

        [[nodiscard]] bool holds(std::uint32_t leaf) const noexcept {
            return leaf >= first && leaf - first < count;
        }

        // The leaf of the value behind the pointer that a leaf of the root holds.
        [[nodiscard]] std::uint32_t toValue(std::uint32_t leaf) const noexcept {
            return picked ? 0 : leaf - first;
        }
    };

    // A block with the blocks it goes on to, those whose branches decide whether it runs, and whether it ever runs, which a branch on a constant may rule out.
    struct Block {
        std::uint32_t function = 0;
        bool runs = false;
        std::uint32_t terminator = kNone;
        std::vector<std::uint32_t> successors;
        std::vector<std::uint32_t> controllers;
    };

    // A function with its blocks, its parameters and, in the blocks that run, the instructions that return a value and that call other functions.
    struct Function {
        std::uint32_t firstBlock = 0;
        std::uint32_t blockCount = 0;
        std::vector<std::uint32_t> parameters;
        std::vector<std::uint32_t> returns;
        std::vector<std::uint32_t> calls;
    };

    // Reads the words of a module that glslang wrote, which outlive it. Throws `std::runtime_error` for words that are no module.
    explicit SpirvGraph(std::span<const std::uint32_t> words);

    [[nodiscard]] const std::vector<Instruction>& getInstructions() const noexcept {
        return instructions;
    }

    [[nodiscard]] const std::vector<Block>& getBlocks() const noexcept {
        return blocks;
    }

    [[nodiscard]] const std::vector<Function>& getFunctions() const noexcept {
        return functions;
    }

    [[nodiscard]] std::uint32_t getBound() const noexcept {
        return static_cast<std::uint32_t>(definitions.size());
    }

    [[nodiscard]] std::uint32_t getEntry() const noexcept {
        return entry;
    }

    // The function that an id names or is a parameter of, the block that a label names and the instruction that makes an id.
    [[nodiscard]] std::uint32_t getFunction(std::uint32_t id) const noexcept {
        return places[id];
    }

    [[nodiscard]] std::uint32_t getBlock(std::uint32_t label) const noexcept {
        return places[label];
    }

    [[nodiscard]] std::uint32_t getDefinition(std::uint32_t id) const noexcept {
        return definitions[id];
    }

    [[nodiscard]] std::span<const std::uint32_t> getIds(const Instruction& instruction) const noexcept {
        return std::span(ids).subspan(instruction.firstId, instruction.idCount);
    }

    // The type of a value, or of what a pointer points to, and the number of its leaves, which is none for an id that is no value.
    [[nodiscard]] const Type& getType(std::uint32_t type) const;
    [[nodiscard]] std::uint32_t getTypeOf(std::uint32_t id) const noexcept;
    [[nodiscard]] std::uint32_t countLeaves(std::uint32_t id) const;

    // The storage class of a variable or of a pointer parameter.
    [[nodiscard]] std::uint32_t getStorage(std::uint32_t root) const;

    // The place that an id points to, or nothing for an id that is no pointer.
    [[nodiscard]] const Pointer* findPointer(std::uint32_t id) const noexcept;

    // The first leaf of a part of a composite type, whose type takes the place of the one given.
    [[nodiscard]] std::uint32_t enter(std::uint32_t& type, std::uint32_t part) const;

    // The value of a decoration of an id, or `kNone` without it.
    [[nodiscard]] std::uint32_t findDecoration(std::uint32_t id, std::uint32_t decoration) const noexcept;

  private:
    static constexpr std::size_t kHeaderWords = 5;
    static constexpr std::size_t kBoundWord = 3;

    class Parser;

    std::vector<Instruction> instructions;
    std::vector<Block> blocks;
    std::vector<Function> functions;
    std::vector<std::uint32_t> ids;
    std::vector<std::uint32_t> definitions;
    std::vector<std::uint32_t> places;
    std::map<std::uint32_t, Type> types;
    std::map<std::uint32_t, Pointer> pointers;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> decorations;
    std::uint32_t entry = kNone;

    void addType(const Instruction& instruction);
    void addPointer(const Instruction& instruction);
    void addToFunction(std::uint32_t index);
    void findSuccessors(Block& block) const;
    void findRunning(Function& function);
    void findControllers(const Function& function);
    [[nodiscard]] std::optional<bool> evaluate(std::uint32_t condition) const;
};

} // namespace haylen::shaderc
