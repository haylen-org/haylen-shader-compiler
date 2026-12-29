#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "ShaderSource.hpp"

namespace haylen::shaderc {

// The lines of the source that the instructions of a SPIR-V module name with "OpLine". While a module compiles, its lines are numbers of one file without a name, so everything made of the module is the same wherever its lines stand in the source, and only the finished code of a target takes their files and lines.
class SpirvLines {
  public:
    // A line of a file of the source.
    struct Place {
        int file = 0;
        int line = 0;

        friend bool operator==(const Place&, const Place&) = default;
    };

    // Leaves out the text of the source that glslang writes into a module, which holds the lines that no code reads.
    [[nodiscard]] static std::vector<std::uint32_t> removeText(const std::vector<std::uint32_t>& words);

    // Gives every line of a module the number that the function returns for its number.
    static void renumber(std::vector<std::uint32_t>& words, const std::function<int(int)>& numberOf);

    // Numbers the places that the lines of a module have in the source from 1 on in the order the module first names them, leaves out a line that repeats the one before it in its block, and returns the places by their numbers.
    [[nodiscard]] static std::vector<Place> gather(std::vector<std::uint32_t>& words, const std::function<Place(int)>& placeOf);

    // Gives the lines of a finished module their files and lines, and the module the text of its source, whose file is the one given.
    [[nodiscard]] static std::vector<std::uint32_t> restore(const std::vector<std::uint32_t>& words, const std::vector<Place>& places, const ShaderSource& source, int file, std::string_view text);

    // Gives the "#line" directives of the code of a target their files and lines.
    [[nodiscard]] static std::string restore(std::string_view code, const std::vector<Place>& places, const ShaderSource& source);

  private:
    static constexpr std::size_t kHeaderWords = 5;
    static constexpr std::size_t kBoundWord = 3;
    static constexpr std::size_t kMaxInstructionWords = 0xffff;

    static void forEach(const std::vector<std::uint32_t>& words, const std::function<void(std::uint32_t opcode, std::size_t position, std::size_t count)>& visit);
    static void append(std::vector<std::uint32_t>& words, std::uint32_t opcode, const std::vector<std::uint32_t>& operands, std::string_view text);
};

} // namespace haylen::shaderc
