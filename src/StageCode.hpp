#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "haylen/shaderc/PackedCode.hpp"

namespace haylen::shaderc {

// The code of a form of a stage after the preprocessor of GLSL, without its comments, its empty lines and the branches of "#if" that the form leaves out. The code decides everything that the form compiles to but the places of its lines, so the stage cache finds what a form gave by it, and a comment or a line that the form leaves out changes nothing of it. Its lines number themselves from 1 on, and the lines of `StageText` that hold them give each number its place.
class StageCode {
  public:
    // Reads the text that glslang writes for a stage of `StageText`.
    explicit StageCode(std::string_view preprocessed);

    // The code of a stage that the preprocessor refuses, which no cache keeps: a stage of that many lines, each one with its own number.
    [[nodiscard]] static StageCode refused(std::size_t lineCount);

    // Whether the text tells the code from every other one, as it does unless the preprocessor refused the stage.
    [[nodiscard]] bool isWhole() const noexcept {
        return whole;
    }

    [[nodiscard]] std::string readText() const;
    [[nodiscard]] std::vector<int> readLines() const;
    [[nodiscard]] std::size_t hash() const noexcept;

    // The number of the line of the code that a line of `StageText` holds, or of the next one when it holds none, since glslang may give a statement the line that its scanner stands at.
    [[nodiscard]] static int numberOf(std::span<const int> lines, int line);

    friend bool operator==(const StageCode&, const StageCode&) = default;

  private:
    PackedCode text;
    PackedCode lines;
    bool whole = true;

    StageCode() = default;
    void keepLines(std::span<const int> kept);
};

} // namespace haylen::shaderc
