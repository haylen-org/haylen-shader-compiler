#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace haylen::shaderc {

// Reads the groups of a "@variants" tag: a feature that every variant takes, "[a|b c]" for none or one of the alternatives, and "(a|b c)" for exactly one of them.
class VariantsParser {
  public:
    struct Group {
        std::vector<std::vector<std::string>> alternatives;
        bool optional = false;
        bool named = true;
    };

    struct Result {
        std::vector<Group> groups;
        std::string error;
        // The offset in the text of the character the error is about.
        std::size_t position = 0;
    };

    [[nodiscard]] static Result parse(std::string_view text);

  private:
    [[nodiscard]] static bool isNameCharacter(char character) noexcept;
};

} // namespace haylen::shaderc
