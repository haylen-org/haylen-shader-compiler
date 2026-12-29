#include "StageCode.hpp"

#include <algorithm>
#include <cstring>
#include <numeric>

namespace haylen::shaderc {

// Everything in front of the "#line" directive that starts the stage, such as the extensions and the constants, belongs to no line. The preprocessor indents a line as the source does, which changes nothing of the code.
StageCode::StageCode(std::string_view preprocessed) {
    static constexpr std::string_view kStart = "#line 1\n";
    std::string code;
    std::vector<int> kept;
    int number = 0;
    std::size_t start = 0;
    while (start < preprocessed.size()) {
        const std::size_t newline = preprocessed.find('\n', start);
        const std::size_t end = newline == std::string_view::npos ? preprocessed.size() : newline + 1;
        const std::string_view line = preprocessed.substr(start, end - start);
        start = end;
        const std::size_t first = line.find_first_not_of(" \n");
        const bool holdsCode = first != std::string_view::npos;
        if (holdsCode) {
            code += line.substr(first);
        }
        if (number == 0) {
            number = line == kStart ? 1 : 0;
            continue;
        }
        if (holdsCode) {
            kept.push_back(number);
        }
        ++number;
    }
    text = PackedCode(code);
    keepLines(kept);
}

StageCode StageCode::refused(std::size_t lineCount) {
    std::vector<int> every(lineCount);
    std::iota(every.begin(), every.end(), 1);
    StageCode code;
    code.whole = false;
    code.keepLines(every);
    return code;
}

std::string StageCode::readText() const {
    return text.read();
}

// The lines keep their distance to the line before, which repeats and packs into almost nothing.
void StageCode::keepLines(std::span<const int> kept) {
    std::vector<int> distances(kept.size());
    std::adjacent_difference(kept.begin(), kept.end(), distances.begin());
    lines = PackedCode(std::string_view(reinterpret_cast<const char*>(distances.data()), distances.size() * sizeof(int)));
}

std::vector<int> StageCode::readLines() const {
    const std::string bytes = lines.read();
    std::vector<int> read(bytes.size() / sizeof(int));
    std::memcpy(read.data(), bytes.data(), bytes.size());
    std::partial_sum(read.begin(), read.end(), read.begin());
    return read;
}

std::size_t StageCode::hash() const noexcept {
    return text.hash() ^ (lines.hash() << 1U);
}

int StageCode::numberOf(std::span<const int> lines, int line) {
    if (lines.empty()) {
        return 0;
    }
    const auto found = std::ranges::lower_bound(lines, line);
    return static_cast<int>((found == lines.end() ? std::prev(found) : found) - lines.begin()) + 1;
}

} // namespace haylen::shaderc
