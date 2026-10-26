#include "VariantsParser.hpp"

#include <format>

#include "Names.hpp"

namespace haylen::shaderc {

VariantsParser::Result VariantsParser::parse(std::string_view text) {
    Result result;
    std::size_t position = 0;
    while (position < text.size()) {
        const char character = text[position];
        if (character == ' ' || character == '\t') {
            ++position;
            continue;
        }

        if (character != '[' && character != '(') {
            std::size_t end = position;
            while (end < text.size() && isNameCharacter(text[end])) {
                ++end;
            }
            const std::string_view name = text.substr(position, end - position);
            if (!Names::isIdentifier(name)) {
                return {.error = std::format("The character \"{}\" starts no feature and no group. Name a feature, or open a group with \"[\" or \"(\".", character), .position = position};
            }
            result.groups.push_back({.alternatives = {{std::string(name)}}, .named = false});
            position = end;
            continue;
        }

        // A group lists its alternatives between its brackets, separated by "|", each one the features it takes.
        const char closing = character == '[' ? ']' : ')';
        Group group{.optional = character == '['};
        std::vector<std::string> alternative;
        const std::size_t opened = position++;
        bool closed = false;
        while (position < text.size() && !closed) {
            const char inside = text[position];
            if (inside == ' ' || inside == '\t') {
                ++position;
            } else if (inside == '|' || inside == closing) {
                if (alternative.empty()) {
                    return {.error = "A group has an empty alternative. Write the features of every alternative between the \"|\" of the group.", .position = position};
                }
                group.alternatives.push_back(std::move(alternative));
                alternative.clear();
                closed = inside == closing;
                ++position;
            } else if (isNameCharacter(inside)) {
                std::size_t end = position;
                while (end < text.size() && isNameCharacter(text[end])) {
                    ++end;
                }
                const std::string_view name = text.substr(position, end - position);
                if (!Names::isIdentifier(name)) {
                    return {.error = std::format("The feature \"{}\" is not an identifier.", name), .position = position};
                }
                alternative.emplace_back(name);
                position = end;
            } else {
                return {.error = std::format("The character \"{}\" does not belong in a group. A group holds features separated by \"|\" and ends with \"{}\".", inside, closing), .position = position};
            }
        }
        if (!closed) {
            return {.error = std::format("The group has no \"{}\" at its end.", closing), .position = opened};
        }
        result.groups.push_back(std::move(group));
    }
    return result;
}

bool VariantsParser::isNameCharacter(char character) noexcept {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || (character >= '0' && character <= '9') || character == '_';
}

} // namespace haylen::shaderc
