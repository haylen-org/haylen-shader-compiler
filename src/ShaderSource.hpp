#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "haylen/shaderc/Diagnostic.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// A source after its tags: the code of every stage with the blocks it includes pasted in, where every line keeps the file and the line it comes from, and the programs of the stages.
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

    // A "@requires" tag, which a stage or a block that a stage includes gives, for every variant, or with "feature=" for the variants that take the feature, whose bit in the keys of the variants is `featureBit`.
    struct RequirementTag {
        Package::Requirement requirement = Package::Requirement::Subgroups;
        std::string feature;
        std::uint64_t featureBit = 0;
        Location location;
        Location featureLocation;
    };

    // A stream frame that a stage declares with the type "textureFrame", with the slot of its texture, the slot of the texture of its chroma and the slot of its conversion block, and the place in the lines of the stage of the line that declares it.
    struct Frame {
        std::string name;
        int texture = 0;
        int chroma = 0;
        int conversion = 0;
        std::size_t line = 0;
        Location location;
    };

    // A stage with the tags written in it and in the blocks it includes, and the stream frames it declares.
    struct Stage {
        std::string name;
        Package::Stage kind = Package::Stage::Vertex;
        Location location;
        std::vector<Line> lines;
        std::vector<SampleTag> sampleTags;
        std::vector<SamplerTag> samplerTags;
        std::vector<PropertyTag> propertyTags;
        std::vector<RequirementTag> requirementTags;
        std::vector<Frame> frames;

        // The bits of the requirements of the stage in the variant of the key, as `Package::requirementBit` gives them.
        [[nodiscard]] unsigned getRequirements(std::uint64_t key) const noexcept;

        // The place in the files of a line that `StageText` numbers from 1 on, or the place of the stage for a number without a line.
        [[nodiscard]] Location locate(int number, int column = 0) const noexcept;
    };

    // A program, which pairs a vertex stage and a fragment stage or runs one compute stage.
    struct Program {
        std::string name;
        Location location;
        Package::Kind kind = Package::Kind::Render;
        std::size_t vertex = 0;
        std::size_t fragment = 0;
        std::size_t compute = 0;

        // The stages of the program in their order, the vertex and the fragment stage of a render program or the compute stage of a compute program.
        [[nodiscard]] std::vector<std::size_t> getStages() const;
    };

    // A feature that a "@feature" tag declares, with the defines that a variant which takes it compiles with, or that a "@constant" tag declares, with the boolean constant that the code reads, true in the variants that take it. Its place in the list is its bit in the keys of the variants and the id of its constant.
    struct Feature {
        std::string name;
        std::vector<std::string> defines;
        std::string constant;
        Location location;
    };

    // A part of the code that a "@switch" tag declares, with the boolean constant that guards it. The part leaves a program as the device makes it and never gives a variant.
    struct Switch {
        std::string name;
        std::string constant;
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

    // The attributes that an "@attributes" tag names, as the bits of their features, whose vertex inputs take the names of the features, with the files that hold no code of the shader itself: the one with the tag and those that it includes.
    struct Attributes {
        std::uint64_t features = 0;
        std::set<int> library;
    };

    // The paths of the files of the source, and the name of each one that the compiled code gives its lines, unique among the files: the path from the folder of the input, or for a file outside that folder from the include folder that holds it.
    std::vector<std::string> files;
    std::vector<std::string> names;

    // Every file that was read, its name with the number and the text of each line, which with the options of a compilation decides its package.
    std::string contents;

    // The same without what decides nothing of a package that keeps no places: the numbers of the lines, the comments of the code and the lines that hold nothing else.
    std::string code;
    std::vector<Stage> stages;
    std::vector<Program> programs;
    std::vector<Feature> features;
    std::vector<Switch> switches;
    std::vector<Variants> variants;
    Attributes attributes;

    // The properties of every stage, each name once, in the order the stages first give them.
    std::vector<Package::Property> properties;

    // The features that a material graph names in its `features`, or nothing for a graph without the list and for any other source.
    std::optional<std::vector<std::string>> graphFeatures;

    // The bits of the requirements of every stage of the program in the variant of the key.
    [[nodiscard]] unsigned getRequirements(const Program& program, std::uint64_t key) const noexcept;

    [[nodiscard]] Diagnostic diagnose(const Location& location, std::string message) const;
};

} // namespace haylen::shaderc
