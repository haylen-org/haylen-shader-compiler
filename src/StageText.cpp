#include "StageText.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <format>
#include <optional>
#include <string_view>

#include "CodeText.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

StageText::StageText(const ShaderSource& rendered) : source(rendered) {
    for (std::size_t stage = 0; stage < source.stages.size(); ++stage) {
        for (const FrameLowering::Form frames : {FrameLowering::Form::Planes, FrameLowering::Form::Combined, FrameLowering::Form::External}) {
            if (frames == FrameLowering::Form::Planes || !source.stages[stage].frames.empty()) {
                codes.emplace(std::pair(stage, frames), render(source.stages[stage], frames));
            }
        }
    }
}

const std::string& StageText::getCode(const StageForm& form) const {
    return codes.at({form.stage, form.frames});
}

// The requirements of a stage turn on the extensions of GLSL that give it their functions and variables, and the constants follow the defines, which the code they guard may name.
std::string StageText::makePreamble(const StageForm& form) const {
    // The subgroup functions that every target with subgroups runs: the size and the index of the invocation, votes, reductions and scans, ballots, broadcasts and shuffles.
    static constexpr std::array<std::string_view, 5> kSubgroupExtensions = {"GL_KHR_shader_subgroup_basic", "GL_KHR_shader_subgroup_vote", "GL_KHR_shader_subgroup_arithmetic", "GL_KHR_shader_subgroup_ballot", "GL_KHR_shader_subgroup_shuffle"};
    std::string preamble;
    if ((form.requirements & Package::requirementBit(Package::Requirement::Subgroups)) != 0) {
        for (const std::string_view extension : kSubgroupExtensions) {
            preamble += std::format("#extension {} : require\n", extension);
        }
    }
    if ((form.requirements & Package::requirementBit(Package::Requirement::Multiview)) != 0) {
        preamble += "#extension GL_EXT_multiview : require\n";
    }
    for (std::size_t bit = 0; bit < source.features.size(); ++bit) {
        if ((form.features & (std::uint64_t{1} << bit)) != 0) {
            for (const std::string& define : source.features[bit].defines) {
                preamble += std::format("#define {} 1\n", define);
            }
        }
    }
    if (form.storage) {
        preamble += std::format("#define {} 1\n", Package::kStorageDefine);
    }
    if (!source.stages[form.stage].frames.empty()) {
        preamble += FrameLowering::kReadDefine;
    }
    return preamble + makeConstants(form);
}

bool StageText::compilesValues(const StageForm& form) const noexcept {
    for (std::size_t bit = 0; bit < source.features.size(); ++bit) {
        if (!source.features[bit].constant.empty() && (form.specialized & (std::uint64_t{1} << bit)) == 0) {
            return true;
        }
    }
    for (std::size_t place = 0; place < source.switches.size(); ++place) {
        if ((form.specialized & Package::switchBit(place)) == 0) {
            return true;
        }
    }
    return false;
}

std::string StageText::describe(const ShaderSource& source, const ShaderSource::Stage& stage, FrameLowering::Form frames) {
    std::string text = "#version 450\n#extension GL_GOOGLE_cpp_style_line_directive : require\n";
    int file = -1;
    int next = 0;
    for (std::size_t index = 0; index < stage.lines.size(); ++index) {
        const ShaderSource::Line& line = stage.lines[index];
        if (line.file != file || line.number != next) {
            text += std::format("#line {} \"{}\"\n", line.number, source.names[static_cast<std::size_t>(line.file)]);
            file = line.file;
        }
        text += lineOf(stage, index, frames);
        text += '\n';
        next = line.number + 1;
    }
    return text;
}

std::string StageText::render(const ShaderSource::Stage& stage, FrameLowering::Form frames) {
    std::string text = "#version 450\n#line 1\n";
    for (std::size_t index = 0; index < stage.lines.size(); ++index) {
        text += lineOf(stage, index, frames);
        text += '\n';
    }
    return text;
}

// The line that declares a stream frame takes the code of the form of the target, and "__LINE__" the number of the line in its file.
std::string StageText::lineOf(const ShaderSource::Stage& stage, std::size_t index, FrameLowering::Form frames) {
    static constexpr std::string_view kLineMacro = "__LINE__";
    const auto frame = std::ranges::find(stage.frames, index, &ShaderSource::Frame::line);
    if (frame != stage.frames.end()) {
        return FrameLowering::lower(*frame, frames);
    }

    std::string line = stage.lines[index].text;
    for (std::optional<std::size_t> found = CodeText::findWord(line, kLineMacro); found; found = CodeText::findWord(line, kLineMacro)) {
        line.replace(*found, kLineMacro.size(), std::to_string(stage.lines[index].number));
    }
    return line;
}

// A constant is a specialization constant, whose id is the bit of its feature and which a device sets to the bit of the key of the variant, or the value of the variant, whose branches `StageMaker` folds. The constant of a switch is a specialization constant too, or `true` in the code that holds every part.
std::string StageText::makeConstants(const StageForm& form) const {
    std::string constants;
    for (std::size_t bit = 0; bit < source.features.size(); ++bit) {
        const std::string& name = source.features[bit].constant;
        if (name.empty()) {
            continue;
        }
        if ((form.specialized & (std::uint64_t{1} << bit)) != 0) {
            constants += specialize(static_cast<int>(bit), name);
        } else {
            const bool value = (form.features & (std::uint64_t{1} << bit)) != 0;
            constants += std::format("const bool {} = {};\n", name, value ? "true" : "false");
        }
    }
    for (std::size_t place = 0; place < source.switches.size(); ++place) {
        const std::uint64_t bit = Package::switchBit(place);
        const std::string& name = source.switches[place].constant;
        constants += (form.specialized & bit) != 0 ? specialize(std::countr_zero(bit), name) : std::format("const bool {} = true;\n", name);
    }
    return constants;
}

std::string StageText::specialize(int id, std::string_view name) {
    return std::format("layout(constant_id = {}) const bool {} = false;\n", id, name);
}

} // namespace haylen::shaderc
