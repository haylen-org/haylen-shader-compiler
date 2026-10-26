#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "haylen/shaderc/Diagnostic.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// A source after its tags: the code of every stage with the blocks it includes pasted in, where every line keeps the file and the line it comes from, and the programs that pair the stages.
struct ShaderSource {
    // A place in one of the files of the source, which a file index names.
    struct Location {
        int file = 0;
        int line = 0;
        int column = 0;
    };

    struct Line {
        int file = 0;
        int number = 0;
        std::string text;
    };

    struct SampleTag {
        std::string texture;
        Package::SampleType type = Package::SampleType::Float;
        Location location;
    };

    struct SamplerTag {
        std::string sampler;
        Package::SamplerType type = Package::SamplerType::Filtering;
        Location location;
    };

    // A "@property" tag, with the place of each attribute it gives, by the name of the attribute.
    struct PropertyTag {
        Package::Property property;
        Location location;
        std::vector<std::pair<std::string, Location>> attributes;
    };

    // A stage with the tags written in it and in the blocks it includes.
    struct Stage {
        std::string name;
        Package::Stage kind = Package::Stage::Vertex;
        Location location;
        std::vector<Line> lines;
        std::vector<SampleTag> sampleTags;
        std::vector<SamplerTag> samplerTags;
        std::vector<PropertyTag> propertyTags;
    };

    struct Program {
        std::string name;
        Location location;
        std::size_t vertex = 0;
        std::size_t fragment = 0;
    };

    // A feature that a "@feature" tag declares, with the defines that a variant which takes it compiles with. Its place in the list is its bit in the keys of the variants.
    struct Feature {
        std::string name;
        std::vector<std::string> defines;
        Location location;
    };

    // A group of a "@variants" tag: the alternatives it picks one of, each a list of features, whether it may pick none, and whether the names of the variants show what it picks.
    struct Group {
        std::vector<std::vector<std::size_t>> alternatives;
        bool optional = false;
        bool named = true;
    };

    // A "@variants" tag of a program, or of every program without one of its own when its program is "*".
    struct Variants {
        std::string program;
        Location location;
        std::vector<Group> groups;
    };

    std::vector<std::string> files;
    std::vector<Stage> stages;
    std::vector<Program> programs;
    std::vector<Feature> features;
    std::vector<Variants> variants;

    // The properties of every stage, each name once, in the order the stages first give them.
    std::vector<Package::Property> properties;

    [[nodiscard]] Diagnostic diagnose(const Location& location, std::string message) const;
};

} // namespace haylen::shaderc
