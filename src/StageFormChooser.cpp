#include "StageFormChooser.hpp"

#include <algorithm>

#include "CodeText.hpp"

namespace haylen::shaderc {

StageFormChooser::StageFormChooser(const ShaderSource& compiled, std::uint64_t taken) : source(compiled), varying(taken) {
    for (std::size_t place = 0; place < source.switches.size(); ++place) {
        switches |= Package::switchBit(place);
    }
    for (const ShaderSource::Stage& stage : source.stages) {
        names.push_back(findNames(stage));
    }
}

// A constant that no variant takes is false in every program, so its value compiles into the code of every target, which then holds no branch that no program runs. The constant of a switch belongs to no variant, so every target that specializes constants keeps it.
StageForm StageFormChooser::choose(std::size_t stage, std::uint64_t key, Package::Target target) const {
    const ShaderSource::Stage& compiled = source.stages[stage];
    const Names& named = names[stage];
    const std::uint64_t specialized = Package::specializes(target) ? named.constants & (varying | switches) : 0;
    return {
        .stage = stage,
        .features = key & (named.defines | named.constants) & ~specialized,
        .specialized = specialized,
        .requirements = compiled.getRequirements(key),
        .storage = named.storage && Package::readsStorageBuffers(target),
        .frames = compiled.frames.empty() ? FrameLowering::Form::Planes : FrameLowering::formOf(target),
    };
}

// A stage names a define or a constant when a line of its code, without comments, holds it as a word. A macro that pastes words may make the name of any of them, so a stage with one names them all.
StageFormChooser::Names StageFormChooser::findNames(const ShaderSource::Stage& stage) const {
    std::vector<std::string> code;
    bool inComment = false;
    for (const ShaderSource::Line& line : stage.lines) {
        code.push_back(CodeText::withoutComments(line.text, inComment));
    }

    const bool pastes = std::ranges::any_of(code, [](const std::string& line) { return line.find("##") != std::string::npos; });
    Names named{.storage = pastes || hasWord(code, Package::kStorageDefine)};
    for (std::size_t place = 0; place < source.features.size(); ++place) {
        const ShaderSource::Feature& feature = source.features[place];
        const std::uint64_t bit = std::uint64_t{1} << place;
        if (pastes || std::ranges::any_of(feature.defines, [&code](const std::string& define) { return hasWord(code, define); })) {
            named.defines |= bit;
        }
        if (!feature.constant.empty() && (pastes || hasWord(code, feature.constant))) {
            named.constants |= bit;
        }
    }
    for (std::size_t place = 0; place < source.switches.size(); ++place) {
        if (pastes || hasWord(code, source.switches[place].constant)) {
            named.constants |= Package::switchBit(place);
        }
    }
    return named;
}

bool StageFormChooser::hasWord(const std::vector<std::string>& code, std::string_view word) {
    return std::ranges::any_of(code, [word](const std::string& line) { return CodeText::hasWord(line, word); });
}

} // namespace haylen::shaderc
