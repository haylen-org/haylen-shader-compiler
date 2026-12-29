#include "TagChecker.hpp"

#include <format>

#include "CodeText.hpp"
#include "DeclarationChecker.hpp"

namespace haylen::shaderc {

TagChecker::TagChecker(const ShaderSource& checked) : source(checked), stages(checked.stages.size()) {}

void TagChecker::add(std::size_t stage, const Declarations& declarations) {
    Stage& names = stages[stage];
    names.compiled = true;
    for (const Declarations::Texture& texture : declarations.textures) {
        names.textures.insert(texture.name);
    }
    for (const Declarations::Sampler& sampler : declarations.samplers) {
        names.samplers.insert(sampler.name);
    }
    for (const Declarations::Block& block : declarations.blocks) {
        for (const Declarations::Member& member : block.members) {
            names.members.emplace(member.name, member.type);
        }
    }
}

void TagChecker::check(std::vector<Diagnostic>& errors) const {
    for (std::size_t index = 0; index < source.stages.size(); ++index) {
        const Stage& names = stages[index];
        if (!names.compiled) {
            continue;
        }
        const ShaderSource::Stage& stage = source.stages[index];
        for (const ShaderSource::SampleTag& tag : stage.sampleTags) {
            if (!names.textures.contains(tag.texture) && !declaresInCode(index, tag.texture)) {
                errors.push_back(source.diagnose(tag.location, std::format("The {} stage \"{}\" declares no texture named \"{}\".", Package::stageName(stage.kind), stage.name, tag.texture)));
            }
        }
        for (const ShaderSource::SamplerTag& tag : stage.samplerTags) {
            if (!names.samplers.contains(tag.sampler) && !declaresInCode(index, tag.sampler)) {
                errors.push_back(source.diagnose(tag.location, std::format("The {} stage \"{}\" declares no sampler named \"{}\".", Package::stageName(stage.kind), stage.name, tag.sampler)));
            }
        }
        for (const ShaderSource::PropertyTag& tag : stage.propertyTags) {
            DeclarationChecker::checkProperty(tag, stage, names.members, names.textures.contains(tag.property.name), source, errors);
        }
    }
}

// A line of code declares a uniform of the name when, without its comments, it holds the word "uniform" and ends with the name and a semicolon, as a texture or a sampler declares itself on one line.
bool TagChecker::declaresInCode(std::size_t stage, std::string_view name) const {
    bool inComment = false;
    for (const ShaderSource::Line& line : source.stages[stage].lines) {
        const std::string code = CodeText::withoutComments(line.text, inComment);
        const std::size_t end = code.find_last_not_of(" \t\r");
        if (end == std::string::npos || end == 0 || code[end] != ';') {
            continue;
        }

        const std::size_t last = code.find_last_not_of(" \t", end - 1);
        const std::size_t first = last == std::string::npos ? std::string::npos : code.find_last_not_of(CodeText::kWordCharacters, last);
        const std::size_t begin = first == std::string::npos ? 0 : first + 1;
        const bool named = last != std::string::npos && std::string_view(code).substr(begin, last + 1 - begin) == name;
        if (named && CodeText::hasWord(std::string_view(code).substr(0, begin), "uniform")) {
            return true;
        }
    }
    return false;
}

} // namespace haylen::shaderc
