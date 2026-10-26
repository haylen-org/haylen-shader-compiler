#include "Preprocessor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <locale>
#include <sstream>
#include <system_error>
#include <utility>

#include "Names.hpp"
#include "PathText.hpp"
#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

const std::array<std::string_view, 12> Preprocessor::kTags = {"@vs", "@fs", "@block", "@end", "@include", "@include_block", "@program", "@feature", "@variants", "@sample_type", "@sampler_type", "@property"};
const std::array<std::string_view, 5> Preprocessor::kAttributes = {"color", "range", "options", "unit", "group"};

Preprocessor::Preprocessor(std::vector<std::filesystem::path> folders) : includes(std::move(folders)) {}

ShaderSource Preprocessor::run(const std::filesystem::path& input) {
    source = {};
    sections.clear();
    programTags.clear();
    variantsTags.clear();
    visited.clear();
    diagnostics.clear();

    const std::optional<SourceFile> contents = SourceFile::read(input);
    if (!contents) {
        throw CompileError(Diagnostic{.file = PathText::of(input), .message = "The file cannot be read."});
    }
    addFile(input, *contents);
    expandStages();
    collectProperties();
    resolvePrograms();
    resolveVariants();

    if (!diagnostics.empty()) {
        throw CompileError(std::move(diagnostics));
    }
    return std::move(source);
}

void Preprocessor::addFile(const std::filesystem::path& path, const SourceFile& contents) {
    visited.insert(identity(path));
    const auto file = static_cast<int>(source.files.size());
    source.files.push_back(PathText::of(path.lexically_normal()));
    parseFile(file, path, contents);
}

void Preprocessor::parseFile(int file, const std::filesystem::path& path, const SourceFile& contents) {
    std::optional<std::size_t> open;
    bool strayReported = false;
    for (const SourceFile::Line& line : contents.lines) {
        if (line.tag.empty()) {
            if (open) {
                sections[*open].items.push_back({.line = {.file = file, .number = line.number, .text = line.text}});
            } else if (line.codeColumn != 0 && !strayReported) {
                error({file, line.number, line.codeColumn}, "Code outside a stage or a block is never compiled. Move it into an \"@vs\", \"@fs\" or \"@block\" section.");
                strayReported = true;
            }
            continue;
        }

        const std::string& tag = line.tag.front().text;
        const ShaderSource::Location location{file, line.number, line.tag.front().column};
        const bool opens = tag == "@vs" || tag == "@fs" || tag == "@block";
        const bool outside = tag == "@include" || tag == "@program" || tag == "@feature" || tag == "@variants";
        const bool inside = tag == "@include_block" || tag == "@sample_type" || tag == "@sampler_type" || tag == "@property";
        if (std::ranges::find(kTags, tag) == kTags.end()) {
            error(location, std::format("The tag \"{}\" does not exist. The tags are {}.", tag, Names::quoted(kTags, "and")));
            continue;
        }
        if (outside && open) {
            error(location, std::format("The tag \"{}\" is only allowed outside stages and blocks.", tag));
            continue;
        }
        if (inside && !open) {
            error(location, std::format("The tag \"{}\" is only allowed inside a stage or a block.", tag));
            continue;
        }

        if (opens) {
            if (open) {
                error(location, std::format("The {} has no \"@end\" before this tag.", describe(sections[*open])));
            }
            open = openSection(file, line, tag == "@vs" ? SectionKind::Vertex : tag == "@fs" ? SectionKind::Fragment : SectionKind::Block);
            strayReported = false;
        } else if (tag == "@end") {
            if (!open) {
                error(location, "The tag \"@end\" has no stage or block to close.");
                continue;
            }
            checkArguments(file, line, 0);
            open.reset();
        } else if (tag == "@include") {
            includeFile(file, path, line);
        } else if (tag == "@program") {
            addProgram(file, line);
        } else if (tag == "@feature") {
            addFeature(file, line);
        } else if (tag == "@variants") {
            addVariants(file, line);
        } else if (tag == "@include_block") {
            if (checkArguments(file, line, 1) && checkName(file, line, line.tag[1])) {
                sections[*open].items.push_back({.block = line.tag[1].text, .location = {file, line.number, line.tag[1].column}});
            }
        } else if (tag == "@sample_type") {
            addSampleTag(file, line, *open);
        } else if (tag == "@property") {
            addPropertyTag(file, line, *open);
        } else {
            addSamplerTag(file, line, *open);
        }
    }

    if (open) {
        error(sections[*open].location, std::format("The {} has no \"@end\".", describe(sections[*open])));
    }
}

std::size_t Preprocessor::openSection(int file, const SourceFile::Line& line, SectionKind kind) {
    Section section{.kind = kind, .location = {file, line.number, line.tag.front().column}};
    if (checkArguments(file, line, 1) && checkName(file, line, line.tag[1])) {
        const std::string& name = line.tag[1].text;
        const std::optional<std::size_t> existing = findSection(name, kind == SectionKind::Block);
        if (existing) {
            const Section& taken = sections[*existing];
            error({file, line.number, line.tag[1].column}, std::format("The name \"{}\" is already the {} declared {}.", name, kindName(taken.kind), describe(taken.location)));
        } else {
            section.name = name;
        }
    }
    sections.push_back(std::move(section));
    return sections.size() - 1;
}

void Preprocessor::includeFile(int file, const std::filesystem::path& from, const SourceFile::Line& line) {
    if (line.tag.size() < 2) {
        error({file, line.number, line.tag.front().column}, std::string(usageOf("@include")));
        return;
    }

    // The path is the rest of the line, so it may hold spaces.
    const SourceFile::Word& first = line.tag[1];
    const SourceFile::Word& last = line.tag.back();
    const auto start = static_cast<std::size_t>(first.column - 1);
    const std::string text = line.text.substr(start, static_cast<std::size_t>(last.column - 1) + last.text.size() - start);
    const ShaderSource::Location location{file, line.number, first.column};

    const std::optional<std::filesystem::path> found = resolve(from, PathText::from(text));
    if (!found) {
        error(location, std::format("The file \"{}\" is neither next to this file nor in an include folder.", text));
        return;
    }
    if (visited.contains(identity(*found))) {
        return;
    }
    const std::optional<SourceFile> contents = SourceFile::read(*found);
    if (!contents) {
        error(location, std::format("The file \"{}\" cannot be read.", PathText::of(*found)));
        return;
    }
    addFile(*found, *contents);
}

void Preprocessor::addProgram(int file, const SourceFile::Line& line) {
    if (!checkArguments(file, line, 3)) {
        return;
    }
    bool named = true;
    for (std::size_t index = 1; index <= 3; ++index) {
        named = checkName(file, line, line.tag[index]) && named;
    }
    if (!named) {
        return;
    }

    const std::string& name = line.tag[1].text;
    const auto existing = std::ranges::find(programTags, name, &ProgramTag::name);
    if (existing != programTags.end()) {
        error({file, line.number, line.tag[1].column}, std::format("The program \"{}\" is already declared {}.", name, describe(existing->location)));
        return;
    }
    programTags.push_back({
        .name = name,
        .location = {file, line.number, line.tag.front().column},
        .vertex = line.tag[2].text,
        .vertexLocation = {file, line.number, line.tag[2].column},
        .fragment = line.tag[3].text,
        .fragmentLocation = {file, line.number, line.tag[3].column},
    });
}

void Preprocessor::addFeature(int file, const SourceFile::Line& line) {
    if (line.tag.size() < 3) {
        error({file, line.number, line.tag.front().column}, std::string(usageOf("@feature")));
        return;
    }
    bool named = true;
    for (std::size_t index = 1; index < line.tag.size(); ++index) {
        named = checkName(file, line, line.tag[index]) && named;
    }
    if (!named) {
        return;
    }

    const std::string& name = line.tag[1].text;
    const ShaderSource::Location location{file, line.number, line.tag[1].column};
    const auto existing = std::ranges::find(source.features, name, &ShaderSource::Feature::name);
    if (existing != source.features.end()) {
        error(location, std::format("The feature \"{}\" is already declared {}.", name, describe(existing->location)));
        return;
    }
    if (source.features.size() == Package::kMaxFeatures) {
        error(location, std::format("A source declares at most {} features, which are the bits of the keys of its variants.", Package::kMaxFeatures));
        return;
    }

    ShaderSource::Feature feature{.name = name, .location = location};
    for (std::size_t index = 2; index < line.tag.size(); ++index) {
        feature.defines.push_back(line.tag[index].text);
    }
    source.features.push_back(std::move(feature));
}

void Preprocessor::addVariants(int file, const SourceFile::Line& line) {
    if (line.tag.size() < 3) {
        error({file, line.number, line.tag.front().column}, std::string(usageOf("@variants")));
        return;
    }
    const SourceFile::Word& program = line.tag[1];
    if (program.text != "*" && !checkName(file, line, program)) {
        return;
    }

    // The groups are the rest of the line, whose alternatives may hold spaces.
    const SourceFile::Word& first = line.tag[2];
    const SourceFile::Word& last = line.tag.back();
    const auto start = static_cast<std::size_t>(first.column - 1);
    const std::string_view text = std::string_view(line.text).substr(start, static_cast<std::size_t>(last.column - 1) + last.text.size() - start);
    VariantsParser::Result parsed = VariantsParser::parse(text);
    if (!parsed.error.empty()) {
        error({file, line.number, first.column + static_cast<int>(parsed.position)}, std::move(parsed.error));
        return;
    }
    variantsTags.push_back({.program = program.text, .location = {file, line.number, line.tag.front().column}, .groups = std::move(parsed.groups)});
}

void Preprocessor::resolveVariants() {
    for (const VariantsTag& tag : variantsTags) {
        if (tag.program != "*" && std::ranges::find(source.programs, tag.program, &ShaderSource::Program::name) == source.programs.end()) {
            error(tag.location, std::format("There is no program named \"{}\" for these variants.", tag.program));
            continue;
        }

        ShaderSource::Variants variants{.program = tag.program, .location = tag.location};
        bool resolved = true;
        for (const VariantsParser::Group& group : tag.groups) {
            ShaderSource::Group read{.optional = group.optional, .named = group.named};
            for (const std::vector<std::string>& alternative : group.alternatives) {
                std::vector<std::size_t> features;
                for (const std::string& name : alternative) {
                    const auto found = std::ranges::find(source.features, name, &ShaderSource::Feature::name);
                    if (found == source.features.end()) {
                        error(tag.location, std::format("The feature \"{}\" is not declared. Declare it with \"@feature\", such as \"@feature {} HAYLEN_{}\".", name, name, upper(name)));
                        resolved = false;
                        continue;
                    }
                    features.push_back(static_cast<std::size_t>(found - source.features.begin()));
                }
                read.alternatives.push_back(std::move(features));
            }
            variants.groups.push_back(std::move(read));
        }
        if (resolved) {
            source.variants.push_back(std::move(variants));
        }
    }
}

void Preprocessor::addSampleTag(int file, const SourceFile::Line& line, std::size_t section) {
    if (!checkArguments(file, line, 2) || !checkName(file, line, line.tag[1])) {
        return;
    }
    const std::optional<Package::SampleType> type = Package::sampleTypeFromName(line.tag[2].text);
    if (!type) {
        error({file, line.number, line.tag[2].column}, std::format("The sample type \"{}\" is not {}.", line.tag[2].text, Names::quoted(Package::kSampleTypeNames, "or")));
        return;
    }
    sections[section].sampleTags.push_back({.texture = line.tag[1].text, .type = *type, .location = {file, line.number, line.tag[1].column}});
}

void Preprocessor::addSamplerTag(int file, const SourceFile::Line& line, std::size_t section) {
    if (!checkArguments(file, line, 2) || !checkName(file, line, line.tag[1])) {
        return;
    }
    const std::optional<Package::SamplerType> type = Package::samplerTypeFromName(line.tag[2].text);
    if (!type) {
        error({file, line.number, line.tag[2].column}, std::format("The sampler type \"{}\" is not {}.", line.tag[2].text, Names::quoted(Package::kSamplerTypeNames, "or")));
        return;
    }
    sections[section].samplerTags.push_back({.sampler = line.tag[1].text, .type = *type, .location = {file, line.number, line.tag[1].column}});
}

// The attributes follow the name, each a word, or a word whose value after "=" is a text in double quotes that may hold spaces.
void Preprocessor::addPropertyTag(int file, const SourceFile::Line& line, std::size_t section) {
    if (line.tag.size() < 3) {
        const SourceFile::Word& word = line.tag.size() < 2 ? line.tag.front() : line.tag[1];
        error({file, line.number, word.column}, std::string(usageOf("@property")));
        return;
    }
    if (!checkName(file, line, line.tag[1])) {
        return;
    }

    ShaderSource::PropertyTag tag{.property = {.name = line.tag[1].text}, .location = {file, line.number, line.tag[1].column}};
    bool valid = true;
    std::size_t word = 2;
    while (word < line.tag.size()) {
        const SourceFile::Word& start = line.tag[word];
        const ShaderSource::Location location{file, line.number, start.column};
        const std::size_t equals = start.text.find('=');
        const std::string attribute = start.text.substr(0, equals);
        std::string value;
        ++word;
        if (equals != std::string::npos) {
            value = start.text.substr(equals + 1);
        }

        // A quoted value runs to the next double quote of the line, over the words it spans.
        if (value.starts_with('"')) {
            const std::size_t open = static_cast<std::size_t>(start.column - 1) + equals + 1;
            const std::size_t close = line.text.find('"', open + 1);
            if (close == std::string::npos) {
                error(location, std::format("The value of the attribute \"{}\" opens a double quote that the line never closes.", attribute));
                valid = false;
                break;
            }
            value = line.text.substr(open + 1, close - open - 1);
            while (word < line.tag.size() && static_cast<std::size_t>(line.tag[word].column - 1) <= close) {
                ++word;
            }
        }

        if (std::ranges::find(kAttributes, attribute) == kAttributes.end()) {
            error(location, std::format("The attribute \"{}\" does not exist. The attributes of \"@property\" are {}.", attribute, Names::quoted(kAttributes, "and")));
            valid = false;
            continue;
        }
        if (std::ranges::find(tag.attributes, attribute, &std::pair<std::string, ShaderSource::Location>::first) != tag.attributes.end()) {
            error(location, std::format("The attribute \"{}\" is given twice.", attribute));
            valid = false;
            continue;
        }
        if ((attribute == "color") != (equals == std::string::npos)) {
            error(location, attribute == "color" ? "The attribute \"color\" takes no value." : std::format("The attribute \"{}\" takes a value after \"=\", such as \"{}\".", attribute, attribute == "range" ? "range=0,1" : attribute == "options" ? "options=off,low,high" : attribute == "unit" ? "unit=m" : "group=Surface"));
            valid = false;
            continue;
        }

        tag.attributes.emplace_back(attribute, location);
        valid = readAttribute(location, attribute, value, tag.property) && valid;
    }

    if (tag.property.range && !tag.property.options.empty()) {
        error(tag.location, std::format("The property \"{}\" gives both a range and options, but an integer with options takes the places of its options as its values.", tag.property.name));
        valid = false;
    }
    if (valid) {
        sections[section].propertyTags.push_back(std::move(tag));
    }
}

bool Preprocessor::readAttribute(const ShaderSource::Location& location, std::string_view attribute, std::string_view value, Package::Property& property) {
    if (attribute == "color") {
        property.color = true;
        return true;
    }
    if (attribute == "unit" || attribute == "group") {
        if (value.empty()) {
            error(location, std::format("The attribute \"{}\" takes a text that is not empty.", attribute));
            return false;
        }
        if (attribute == "unit") {
            property.unit = value;
        } else {
            property.group = value;
        }
        return true;
    }

    const std::vector<std::string> items = splitList(value);
    if (attribute == "options") {
        if (std::ranges::any_of(items, &std::string::empty)) {
            error(location, "The attribute \"options\" takes the names of the options separated by commas, none of them empty, such as \"options=off,low,high\".");
            return false;
        }
        property.options = items;
        return true;
    }

    // A range takes two finite numbers, the smaller first.
    std::array<float, 2> numbers{};
    bool read = items.size() == 2;
    for (std::size_t index = 0; read && index < 2; ++index) {
        std::istringstream stream(items[index]);
        stream.imbue(std::locale::classic());
        stream >> std::noskipws >> numbers[index];
        read = !stream.fail() && stream.eof() && std::isfinite(numbers[index]);
    }
    if (!read || numbers[0] >= numbers[1]) {
        error(location, std::format("The attribute \"range\" takes the smallest and the largest number separated by a comma, the smallest first, such as \"range=0,1\", not \"{}\".", value));
        return false;
    }
    property.range = Package::Property::Range{.minimum = numbers[0], .maximum = numbers[1]};
    return true;
}

// Every stage that gives a property of a name gives it the same attributes, and the source keeps each name once.
void Preprocessor::collectProperties() {
    std::vector<ShaderSource::Location> places;
    for (const ShaderSource::Stage& stage : source.stages) {
        for (const ShaderSource::PropertyTag& tag : stage.propertyTags) {
            const auto earlier = std::ranges::find(source.properties, tag.property.name, &Package::Property::name);
            if (earlier == source.properties.end()) {
                source.properties.push_back(tag.property);
                places.push_back(tag.location);
                continue;
            }
            if (*earlier != tag.property) {
                const ShaderSource::Location& place = places[static_cast<std::size_t>(earlier - source.properties.begin())];
                error(tag.location, std::format("The property \"{}\" already has other attributes {}.", tag.property.name, describe(place)));
            }
        }
    }
}

void Preprocessor::expandStages() {
    for (std::size_t index = 0; index < sections.size(); ++index) {
        const Section& section = sections[index];
        if (section.kind == SectionKind::Block || section.name.empty()) {
            continue;
        }

        ShaderSource::Stage stage{.name = section.name, .kind = section.kind == SectionKind::Vertex ? Package::Stage::Vertex : Package::Stage::Fragment, .location = section.location};
        std::vector<std::string> chain;
        expand(index, stage, chain);
        checkTags(stage);
        source.stages.push_back(std::move(stage));
    }
}

void Preprocessor::expand(std::size_t index, ShaderSource::Stage& stage, std::vector<std::string>& chain) {
    const Section& section = sections[index];
    stage.sampleTags.insert(stage.sampleTags.end(), section.sampleTags.begin(), section.sampleTags.end());
    stage.samplerTags.insert(stage.samplerTags.end(), section.samplerTags.begin(), section.samplerTags.end());
    stage.propertyTags.insert(stage.propertyTags.end(), section.propertyTags.begin(), section.propertyTags.end());
    for (const Item& item : section.items) {
        if (item.block.empty()) {
            stage.lines.push_back(item.line);
            continue;
        }

        const std::optional<std::size_t> block = findSection(item.block, true);
        if (!block) {
            error(item.location, std::format("There is no block named \"{}\".", item.block));
            continue;
        }
        if (std::ranges::find(chain, item.block) != chain.end()) {
            error(item.location, std::format("The block \"{}\" includes itself.", item.block));
            continue;
        }
        chain.push_back(item.block);
        expand(*block, stage, chain);
        chain.pop_back();
    }
}

void Preprocessor::checkTags(const ShaderSource::Stage& stage) {
    for (std::size_t index = 0; index < stage.sampleTags.size(); ++index) {
        const ShaderSource::SampleTag& tag = stage.sampleTags[index];
        const auto earlier = std::find_if(stage.sampleTags.begin(), stage.sampleTags.begin() + static_cast<std::ptrdiff_t>(index), [&tag](const ShaderSource::SampleTag& other) { return other.texture == tag.texture && other.type != tag.type; });
        if (earlier != stage.sampleTags.begin() + static_cast<std::ptrdiff_t>(index)) {
            error(tag.location, std::format("The texture \"{}\" already has the sample type \"{}\" {}.", tag.texture, Package::sampleTypeName(earlier->type), describe(earlier->location)));
        }
    }
    for (std::size_t index = 0; index < stage.samplerTags.size(); ++index) {
        const ShaderSource::SamplerTag& tag = stage.samplerTags[index];
        const auto earlier = std::find_if(stage.samplerTags.begin(), stage.samplerTags.begin() + static_cast<std::ptrdiff_t>(index), [&tag](const ShaderSource::SamplerTag& other) { return other.sampler == tag.sampler && other.type != tag.type; });
        if (earlier != stage.samplerTags.begin() + static_cast<std::ptrdiff_t>(index)) {
            error(tag.location, std::format("The sampler \"{}\" already has the type \"{}\" {}.", tag.sampler, Package::samplerTypeName(earlier->type), describe(earlier->location)));
        }
    }
}

void Preprocessor::resolvePrograms() {
    for (const ProgramTag& tag : programTags) {
        const std::optional<std::size_t> vertex = resolveStage(tag.vertex, tag.vertexLocation, Package::Stage::Vertex);
        const std::optional<std::size_t> fragment = resolveStage(tag.fragment, tag.fragmentLocation, Package::Stage::Fragment);
        if (vertex && fragment) {
            source.programs.push_back({.name = tag.name, .location = tag.location, .vertex = *vertex, .fragment = *fragment});
        }
    }
}

std::optional<std::size_t> Preprocessor::resolveStage(const std::string& name, const ShaderSource::Location& location, Package::Stage kind) {
    const auto found = std::ranges::find(source.stages, name, &ShaderSource::Stage::name);
    if (found == source.stages.end()) {
        error(location, std::format("There is no stage named \"{}\".", name));
        return std::nullopt;
    }
    if (found->kind != kind) {
        const bool vertex = kind == Package::Stage::Vertex;
        error(location, std::format("The stage \"{}\" is a {} stage, but the {} name of \"@program\" is the {} stage.", name, Package::stageName(found->kind), vertex ? "second" : "third", Package::stageName(kind)));
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - source.stages.begin());
}

bool Preprocessor::checkArguments(int file, const SourceFile::Line& line, std::size_t count) {
    const std::size_t given = line.tag.size() - 1;
    if (given == count) {
        return true;
    }
    const SourceFile::Word& word = given < count ? line.tag.front() : line.tag[count + 1];
    error({file, line.number, word.column}, std::string(usageOf(line.tag.front().text)));
    return false;
}

bool Preprocessor::checkName(int file, const SourceFile::Line& line, const SourceFile::Word& word) {
    if (Names::isIdentifier(word.text)) {
        return true;
    }
    error({file, line.number, word.column}, std::format("The name \"{}\" is not an identifier. A name starts with a letter or an underscore and goes on with letters, digits and underscores.", word.text));
    return false;
}

std::optional<std::filesystem::path> Preprocessor::resolve(const std::filesystem::path& from, const std::filesystem::path& path) const {
    std::vector<std::filesystem::path> candidates;
    if (path.is_absolute()) {
        candidates.push_back(path);
    } else {
        candidates.push_back(from.parent_path() / path);
        for (const std::filesystem::path& folder : includes) {
            candidates.push_back(folder / path);
        }
    }

    for (const std::filesystem::path& candidate : candidates) {
        std::error_code error;
        if (std::filesystem::is_regular_file(candidate, error)) {
            return candidate.lexically_normal();
        }
    }
    return std::nullopt;
}

std::optional<std::size_t> Preprocessor::findSection(std::string_view name, bool block) const {
    for (std::size_t index = 0; index < sections.size(); ++index) {
        const Section& section = sections[index];
        if (!section.name.empty() && section.name == name && (section.kind == SectionKind::Block) == block) {
            return index;
        }
    }
    return std::nullopt;
}

std::string Preprocessor::describe(const Section& section) const {
    if (section.name.empty()) {
        return std::format("{} that starts {}", kindName(section.kind), describe(section.location));
    }
    return std::format("{} \"{}\"", kindName(section.kind), section.name);
}

std::string Preprocessor::describe(const ShaderSource::Location& location) const {
    return std::format("at line {} of \"{}\"", location.line, source.files[static_cast<std::size_t>(location.file)]);
}

void Preprocessor::error(const ShaderSource::Location& location, std::string message) {
    diagnostics.push_back(source.diagnose(location, std::move(message)));
}

std::vector<std::string> Preprocessor::splitList(std::string_view value) {
    std::vector<std::string> items;
    std::size_t start = 0;
    while (true) {
        const std::size_t comma = value.find(',', start);
        items.emplace_back(value.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start));
        if (comma == std::string_view::npos) {
            return items;
        }
        start = comma + 1;
    }
}

std::string Preprocessor::upper(std::string_view value) {
    std::string text(value);
    std::ranges::transform(text, text.begin(), [](char character) { return character >= 'a' && character <= 'z' ? static_cast<char>(character - 'a' + 'A') : character; });
    return text;
}

std::filesystem::path Preprocessor::identity(const std::filesystem::path& path) {
    std::error_code error;
    const std::filesystem::path canonical = std::filesystem::weakly_canonical(path, error);
    return error ? path.lexically_normal() : canonical;
}

std::string_view Preprocessor::kindName(SectionKind kind) noexcept {
    switch (kind) {
    case SectionKind::Vertex:
        return "vertex stage";
    case SectionKind::Fragment:
        return "fragment stage";
    case SectionKind::Block:
        break;
    }
    return "block";
}

std::string_view Preprocessor::usageOf(std::string_view tag) noexcept {
    if (tag == "@vs") {
        return "The tag \"@vs\" takes the name of the vertex stage, such as \"@vs sprite_vs\".";
    }
    if (tag == "@fs") {
        return "The tag \"@fs\" takes the name of the fragment stage, such as \"@fs sprite_fs\".";
    }
    if (tag == "@block") {
        return "The tag \"@block\" takes the name of the block, such as \"@block lighting\".";
    }
    if (tag == "@end") {
        return "The tag \"@end\" takes no arguments.";
    }
    if (tag == "@include") {
        return "The tag \"@include\" takes the path of a file, such as \"@include haylen/material.glsl\".";
    }
    if (tag == "@include_block") {
        return "The tag \"@include_block\" takes the name of a block, such as \"@include_block lighting\".";
    }
    if (tag == "@program") {
        return "The tag \"@program\" takes the name of the program, its vertex stage and its fragment stage, such as \"@program sprite sprite_vs sprite_fs\".";
    }
    if (tag == "@feature") {
        return "The tag \"@feature\" takes the name of a feature and the defines it compiles with, such as \"@feature shadows HAYLEN_SHADOWS\".";
    }
    if (tag == "@variants") {
        return "The tag \"@variants\" takes a program, or \"*\" for every program without variants of its own, and the groups of features of its variants, such as \"@variants mesh [lit] (uv|maps)\".";
    }
    if (tag == "@sample_type") {
        return "The tag \"@sample_type\" takes a texture and its sample type, such as \"@sample_type shadow_texture unfilterable_float\".";
    }
    if (tag == "@sampler_type") {
        return "The tag \"@sampler_type\" takes a sampler and its type, such as \"@sampler_type shadow_sampler nonfiltering\".";
    }
    return "The tag \"@property\" takes a member of a uniform block or a texture and its attributes, such as \"@property glow range=0,8 unit=m group=Glow\".";
}

} // namespace haylen::shaderc
