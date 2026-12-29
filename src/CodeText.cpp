#include "CodeText.hpp"

namespace haylen::shaderc {

std::string CodeText::withoutComments(std::string_view text, bool& inComment) {
    std::string code;
    std::size_t index = 0;
    while (index < text.size()) {
        if (inComment) {
            const std::size_t close = text.find("*/", index);
            if (close == std::string_view::npos) {
                return code;
            }
            inComment = false;
            index = close + 2;
        } else if (text.substr(index, 2) == "//") {
            return code;
        } else if (text.substr(index, 2) == "/*") {
            inComment = true;
            index += 2;
            code += ' ';
        } else {
            code += text[index];
            ++index;
        }
    }
    return code;
}

std::optional<std::size_t> CodeText::findWord(std::string_view text, std::string_view word, std::size_t from) {
    for (std::size_t place = text.find(word, from); place != std::string_view::npos; place = text.find(word, place + 1)) {
        const std::size_t end = place + word.size();
        const bool before = place > 0 && isWordCharacter(text[place - 1]);
        const bool after = end < text.size() && isWordCharacter(text[end]);
        if (!before && !after) {
            return place;
        }
    }
    return std::nullopt;
}

bool CodeText::hasWord(std::string_view text, std::string_view word) {
    return findWord(text, word).has_value();
}

bool CodeText::endsWithWord(std::string_view text, std::string_view word) {
    const std::size_t last = text.find_last_not_of(" \t");
    if (last == std::string_view::npos) {
        return false;
    }
    const std::string_view kept = text.substr(0, last + 1);
    return kept.ends_with(word) && (kept.size() == word.size() || !isWordCharacter(kept[kept.size() - word.size() - 1]));
}

bool CodeText::isWordCharacter(char character) noexcept {
    return kWordCharacters.find(character) != std::string_view::npos;
}

} // namespace haylen::shaderc
