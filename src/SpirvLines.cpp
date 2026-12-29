#include "SpirvLines.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <map>
#include <utility>

#include <spirv.hpp>

namespace haylen::shaderc {

std::vector<std::uint32_t> SpirvLines::removeText(const std::vector<std::uint32_t>& words) {
    // The language, its version and the file stay in front of the text.
    static constexpr std::uint32_t kSourceWords = 4;
    std::vector<std::uint32_t> kept(words.begin(), words.begin() + kHeaderWords);
    kept.reserve(words.size());
    // clang-format off
    forEach(words, [&words, &kept](std::uint32_t opcode, std::size_t position, std::size_t count) {
        const auto first = words.begin() + static_cast<std::ptrdiff_t>(position);
        if (opcode == spv::OpSource && count > kSourceWords) {
            kept.push_back((kSourceWords << 16U) | opcode);
            kept.insert(kept.end(), first + 1, first + kSourceWords);
        } else if (opcode != spv::OpSourceContinued) {
            kept.insert(kept.end(), first, first + static_cast<std::ptrdiff_t>(count));
        }
    });
    // clang-format on
    return kept;
}

void SpirvLines::renumber(std::vector<std::uint32_t>& words, const std::function<int(int)>& numberOf) {
    // clang-format off
    forEach(words, [&words, &numberOf](std::uint32_t opcode, std::size_t position, std::size_t) {
        if (opcode == spv::OpLine) {
            words[position + 2] = static_cast<std::uint32_t>(numberOf(static_cast<int>(words[position + 2])));
        }
    });
    // clang-format on
}

std::vector<SpirvLines::Place> SpirvLines::gather(std::vector<std::uint32_t>& words, const std::function<Place(int)>& placeOf) {
    std::vector<Place> places;
    std::map<std::pair<int, int>, std::uint32_t> numbers;
    std::vector<std::uint32_t> gathered(words.begin(), words.begin() + kHeaderWords);
    gathered.reserve(words.size());
    std::uint32_t current = 0;
    // clang-format off
    forEach(words, [&](std::uint32_t opcode, std::size_t position, std::size_t count) {
        const auto first = words.begin() + static_cast<std::ptrdiff_t>(position);
        if (opcode != spv::OpLine) {
            gathered.insert(gathered.end(), first, first + static_cast<std::ptrdiff_t>(count));
            const bool endsLine = opcode == spv::OpLabel || opcode == spv::OpNoLine || opcode == spv::OpFunction || opcode == spv::OpFunctionEnd;
            current = endsLine ? 0 : current;
            return;
        }

        const Place place = placeOf(static_cast<int>(words[position + 2]));
        const auto [number, added] = numbers.try_emplace({place.file, place.line}, static_cast<std::uint32_t>(places.size() + 1));
        if (added) {
            places.push_back(place);
        }
        if (number->second != current) {
            current = number->second;
            gathered.insert(gathered.end(), {words[position], words[position + 1], current, words[position + 3]});
        }
    });
    // clang-format on
    words = std::move(gathered);
    return places;
}

// The one string of the module names the file of its lines, and a string of each file takes its place in front of the text.
std::vector<std::uint32_t> SpirvLines::restore(const std::vector<std::uint32_t>& words, const std::vector<Place>& places, const ShaderSource& source, int file, std::string_view text) {
    std::vector<std::uint32_t> restored(words.begin(), words.begin() + kHeaderWords);
    std::map<int, std::uint32_t> strings;
    const auto addString = [&restored, &strings, &source](int added, std::uint32_t id) {
        strings.emplace(added, id);
        append(restored, spv::OpString, {id}, source.names[static_cast<std::size_t>(added)]);
    };
    // clang-format off
    forEach(words, [&](std::uint32_t opcode, std::size_t position, std::size_t count) {
        const auto first = words.begin() + static_cast<std::ptrdiff_t>(position);
        if (opcode == spv::OpString) {
            addString(file, words[position + 1]);
            for (const Place& place : places) {
                if (!strings.contains(place.file)) {
                    addString(place.file, restored[kBoundWord]++);
                }
            }
        } else if (opcode == spv::OpSource) {
            append(restored, opcode, {words[position + 1], words[position + 2], words[position + 3]}, text);
        } else if (opcode == spv::OpLine) {
            const Place& place = places[words[position + 2] - 1];
            restored.insert(restored.end(), {words[position], strings.at(place.file), static_cast<std::uint32_t>(place.line), words[position + 3]});
        } else {
            restored.insert(restored.end(), first, first + static_cast<std::ptrdiff_t>(count));
        }
    });
    // clang-format on
    return restored;
}

std::string SpirvLines::restore(std::string_view code, const std::vector<Place>& places, const ShaderSource& source) {
    static constexpr std::string_view kDirective = "#line ";
    std::string restored;
    restored.reserve(code.size() + code.size() / 4);
    std::size_t start = 0;
    while (start < code.size()) {
        const std::size_t newline = code.find('\n', start);
        const std::size_t end = newline == std::string_view::npos ? code.size() : newline + 1;
        const std::string_view line = code.substr(start, end - start);
        start = end;
        if (!line.starts_with(kDirective)) {
            restored += line;
            continue;
        }

        std::size_t number = 0;
        std::from_chars(line.data() + kDirective.size(), line.data() + line.size(), number);
        const Place& place = places[number - 1];
        restored += std::format("{}{} \"{}\"\n", kDirective, place.line, source.names[static_cast<std::size_t>(place.file)]);
    }
    return restored;
}

void SpirvLines::forEach(const std::vector<std::uint32_t>& words, const std::function<void(std::uint32_t opcode, std::size_t position, std::size_t count)>& visit) {
    std::size_t position = kHeaderWords;
    while (position < words.size()) {
        const std::size_t count = std::max<std::size_t>(words[position] >> 16U, 1);
        visit(words[position] & 0xffffU, position, count);
        position += count;
    }
}

// The characters of a text fill its words from the lowest byte on and end with a zero, and the text of a source goes on in further instructions once one is full.
void SpirvLines::append(std::vector<std::uint32_t>& words, std::uint32_t opcode, const std::vector<std::uint32_t>& operands, std::string_view text) {
    const std::size_t room = (kMaxInstructionWords - 1 - operands.size()) * sizeof(std::uint32_t) - 1;
    const std::string_view written = text.substr(0, room);
    const std::size_t textWords = written.size() / sizeof(std::uint32_t) + 1;
    words.push_back((static_cast<std::uint32_t>(1 + operands.size() + textWords) << 16U) | opcode);
    words.insert(words.end(), operands.begin(), operands.end());
    const std::size_t first = words.size();
    words.resize(first + textWords, 0);
    for (std::size_t character = 0; character < written.size(); ++character) {
        words[first + character / 4] |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(written[character])) << (character % 4 * 8);
    }
    if (written.size() < text.size()) {
        append(words, spv::OpSourceContinued, {}, text.substr(room));
    }
}

} // namespace haylen::shaderc
