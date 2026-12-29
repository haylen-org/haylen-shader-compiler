#include "Names.hpp"

#include <format>
#include <vector>

namespace haylen::shaderc {

bool Names::isIdentifier(std::string_view value) noexcept {
    if (value.empty() || (value.front() >= '0' && value.front() <= '9')) {
        return false;
    }
    for (const char character : value) {
        const bool letter = (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z');
        if (!letter && !(character >= '0' && character <= '9') && character != '_') {
            return false;
        }
    }
    return true;
}

std::string Names::quoted(std::span<const std::string_view> names, std::string_view conjunction) {
    std::vector<std::string> items;
    items.reserve(names.size());
    for (const std::string_view name : names) {
        items.push_back(std::format("\"{}\"", name));
    }
    return joined(items, conjunction);
}

std::string Names::joined(std::span<const std::string> items, std::string_view conjunction) {
    std::string text;
    for (std::size_t index = 0; index < items.size(); ++index) {
        if (index > 0) {
            text += index + 1 == items.size() ? std::format(" {} ", conjunction) : std::string(", ");
        }
        text += items[index];
    }
    return text;
}

} // namespace haylen::shaderc
