#include "VariantExpander.hpp"

#include <algorithm>
#include <format>
#include <map>
#include <utility>

#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

std::vector<VariantExpander::Variant> VariantExpander::expand(const ShaderSource& source) {
    std::vector<Variant> variants;
    std::vector<Diagnostic> errors;
    std::map<std::string, ShaderSource::Location> names;
    for (std::size_t index = 0; index < source.programs.size(); ++index) {
        const ShaderSource::Program& program = source.programs[index];
        std::vector<const ShaderSource::Variants*> tags;
        for (const ShaderSource::Variants& tag : source.variants) {
            if (tag.program == program.name) {
                tags.push_back(&tag);
            }
        }
        if (tags.empty()) {
            for (const ShaderSource::Variants& tag : source.variants) {
                if (tag.program == "*") {
                    tags.push_back(&tag);
                }
            }
        }

        if (tags.empty()) {
            variants.push_back(describe(source, index, Pick{}));
            names.try_emplace(variants.back().name, program.location);
            continue;
        }

        std::map<std::uint64_t, ShaderSource::Location> keys;
        for (const ShaderSource::Variants* tag : tags) {
            for (const Pick& picked : pick(*tag)) {
                Variant variant = describe(source, index, picked);
                if (const auto [found, added] = keys.try_emplace(variant.key, tag->location); !added) {
                    errors.push_back(source.diagnose(tag->location, std::format("The variant \"{}\" takes the same features as a variant of the program \"{}\" that the tag at line {} of \"{}\" declares.", variant.name, program.name, found->second.line, source.files[static_cast<std::size_t>(found->second.file)])));
                    continue;
                }
                if (const auto [found, added] = names.try_emplace(variant.name, tag->location); !added) {
                    errors.push_back(source.diagnose(tag->location, std::format("The name \"{}\" of a variant is already the name of a program declared at line {} of \"{}\".", variant.name, found->second.line, source.files[static_cast<std::size_t>(found->second.file)])));
                    continue;
                }
                variants.push_back(std::move(variant));
            }
        }
    }

    if (!errors.empty()) {
        throw CompileError(std::move(errors));
    }
    return variants;
}

std::vector<VariantExpander::Pick> VariantExpander::pick(const ShaderSource::Variants& variants) {
    std::vector<Pick> picks{Pick{}};
    for (const ShaderSource::Group& group : variants.groups) {
        std::vector<Pick> next;
        for (const Pick& current : picks) {
            if (group.optional) {
                next.push_back(current);
            }
            for (const std::vector<std::size_t>& alternative : group.alternatives) {
                Pick taken = current;
                for (const std::size_t feature : alternative) {
                    const std::uint64_t bit = std::uint64_t{1} << feature;
                    taken.key |= bit;
                    taken.shown |= group.named ? bit : 0;
                }
                next.push_back(taken);
            }
        }
        picks = std::move(next);
    }
    return picks;
}

VariantExpander::Variant VariantExpander::describe(const ShaderSource& source, std::size_t program, const Pick& pick) {
    // The name and the defines list the features in the order the source declares them, so they never depend on the order of the groups.
    Variant variant{.name = source.programs[program].name, .program = program, .key = pick.key};
    for (std::size_t feature = 0; feature < source.features.size(); ++feature) {
        const std::uint64_t bit = std::uint64_t{1} << feature;
        if ((pick.shown & bit) != 0) {
            variant.name += "_" + source.features[feature].name;
        }
        if ((pick.key & bit) != 0) {
            for (const std::string& define : source.features[feature].defines) {
                if (std::ranges::find(variant.defines, define) == variant.defines.end()) {
                    variant.defines.push_back(define);
                }
            }
        }
    }
    return variant;
}

} // namespace haylen::shaderc
