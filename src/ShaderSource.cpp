#include "ShaderSource.hpp"

#include <utility>

namespace haylen::shaderc {

std::vector<std::size_t> ShaderSource::Program::getStages() const {
    if (kind == Package::Kind::Compute) {
        return {compute};
    }
    return {vertex, fragment};
}

unsigned ShaderSource::Stage::getRequirements(std::uint64_t key) const noexcept {
    unsigned requirements = 0;
    for (const RequirementTag& tag : requirementTags) {
        if (tag.featureBit == 0 || (key & tag.featureBit) != 0) {
            requirements |= Package::requirementBit(tag.requirement);
        }
    }
    return requirements;
}

ShaderSource::Location ShaderSource::Stage::locate(int number, int column) const noexcept {
    if (number < 1 || static_cast<std::size_t>(number) > lines.size()) {
        return location;
    }
    const Line& line = lines[static_cast<std::size_t>(number - 1)];
    return {.file = line.file, .line = line.number, .column = column};
}

unsigned ShaderSource::getRequirements(const Program& program, std::uint64_t key) const noexcept {
    unsigned requirements = 0;
    for (const std::size_t stage : program.getStages()) {
        requirements |= stages[stage].getRequirements(key);
    }
    return requirements;
}

Diagnostic ShaderSource::diagnose(const Location& location, std::string message) const {
    return {.file = files.at(static_cast<std::size_t>(location.file)), .line = location.line, .column = location.column, .message = std::move(message)};
}

} // namespace haylen::shaderc
