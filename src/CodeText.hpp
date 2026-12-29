#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace haylen::shaderc {

// The code of the lines of a source as the checks of the compiler read it, without its comments and word by word.
class CodeText {
  public:
    // The characters of the words of the code, which names and keywords are made of.
    static constexpr std::string_view kWordCharacters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";

    // The code of a line without its line comment and the parts inside block comments, which may open on an earlier line and close on a later one.
    [[nodiscard]] static std::string withoutComments(std::string_view text, bool& inComment);

    // The place of the first whole word of the text from a place on, which no other character of a word joins on either side.
    [[nodiscard]] static std::optional<std::size_t> findWord(std::string_view text, std::string_view word, std::size_t from = 0);

    [[nodiscard]] static bool hasWord(std::string_view text, std::string_view word);

    // Whether the last word of the text, after which only white space stands, is the word.
    [[nodiscard]] static bool endsWithWord(std::string_view text, std::string_view word);

    [[nodiscard]] static bool isWordCharacter(char character) noexcept;
};

} // namespace haylen::shaderc
