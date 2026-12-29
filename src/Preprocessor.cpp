#include "Preprocessor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <locale>
#include <sstream>
#include <system_error>
#include <utility>

#include "CodeText.hpp"
#include "FrameLowering.hpp"
#include "JsonParser.hpp"
#include "MaterialGraphWriter.hpp"
#include "Names.hpp"
#include "PathText.hpp"
#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

const std::regex Preprocessor::kFrameDeclaration(R"(\s*layout\s*\(\s*binding\s*=\s*(\d{1,3})\s*,\s*chroma\s*=\s*(\d{1,3})\s*,\s*conversion\s*=\s*(\d{1,3})\s*\)\s*uniform\s+textureFrame\s+([A-Za-z_]\w*)\s*;\s*)");

const std::array<std::string_view, 17> Preprocessor::kTags = {"@vs", "@fs", "@cs", "@block", "@end", "@include", "@include_block", "@program", "@feature", "@constant", "@switch", "@variants", "@attributes", "@sample_type", "@sampler_type", "@property", "@requires"};
const std::array<std::string_view, 5> Preprocessor::kAttributes = {"color", "range", "options", "unit", "group"};

Preprocessor::Preprocessor(std::vector<std::filesystem::path> folders) : includes(std::move(folders)) {}

ShaderSource Preprocessor::run(const std::filesystem::path& input) {
    source = {};
    sections.clear();
    programTags.clear();
    variantsTags.clear();
    attributesTag.reset();
    visited.clear();
    included.clear();
    diagnostics.clear();

    // A file named without a folder lies in the current one, whose empty path not every C++ library makes absolute.
    root = std::filesystem::absolute(input).parent_path();
    if (input.extension() == kGraphExtension) {
        addFile(input, readGraph(input));
        // The shader of a graph holds no trace of its list, which the package keeps, so the list joins what decides the package.
        if (source.graphFeatures) {
            std::string list = "features\n";
            for (const std::string& feature : *source.graphFeatures) {
                list += std::format("feature {}\n", feature);
            }
            source.contents += list;
            source.code += list;
        }
    } else {
        const std::optional<SourceFile> contents = SourceFile::read(input);
        if (!contents) {
            throw CompileError(Diagnostic{.file = PathText::of(input), .message = "The file cannot be read."});
        }
        addFile(input, *contents);
    }
    resolveRequirementFeatures();
    checkConstants();
    expandStages();
    collectProperties();
    resolvePrograms();
    resolveVariants();
    // The variants of a graph already name every attribute that it reads.
    if (input.extension() != kGraphExtension) {
        resolveAttributes();
    }

    if (!diagnostics.empty()) {
        throw CompileError(std::move(diagnostics));
    }
    return std::move(source);
}

// The lines of the surface shader that a material graph writes take the place of the file, so its tags and stages read as those of any source.
SourceFile Preprocessor::readGraph(const std::filesystem::path& input) {
    std::ifstream stream(input, std::ios::binary);
    if (!stream) {
        throw CompileError(Diagnostic{.file = PathText::of(input), .message = "The file cannot be read."});
    }
    const std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    const std::string file = PathText::of(input);
    // clang-format off
    const auto readLibrary = [this, &input](std::string_view include) -> std::optional<SourceFile> {
        const std::optional<std::filesystem::path> path = resolve(input, include);
        return path ? SourceFile::read(*path) : std::nullopt;
    };
    // clang-format on
    MaterialGraphWriter::Source written = MaterialGraphWriter::write(JsonParser::parse(text, file), file, readLibrary);
    source.graphFeatures = std::move(written.features);

    // Each line of the shader takes the line of the graph that wrote it, so a mistake of the code names the node or the line of the function that holds it.
    SourceFile contents = SourceFile::parse(written.text);
    for (SourceFile::Line& line : contents.lines) {
        line.number = written.lines[static_cast<std::size_t>(line.number - 1)];
    }
    return contents;
}

void Preprocessor::addFile(const std::filesystem::path& path, const SourceFile& contents) {
    const auto file = static_cast<int>(source.files.size());
    visited.emplace(identity(path), file);
    included.emplace_back();
    source.files.push_back(PathText::of(path.lexically_normal()));
    source.names.push_back(nameFile(path));
    std::string whole;
    for (const SourceFile::Line& line : contents.lines) {
        whole += std::format("{} {}\n", line.number, line.text);
    }
    const std::string code = describeCode(contents, whole);
    source.contents += std::format("{}\n{}\n{}", source.names.back(), contents.lines.size(), whole);
    source.code += std::format("{}\n{}\n{}", source.names.back(), code.size(), code);
    parseFile(file, path, contents);
}

// A file with "__LINE__", which the numbers of the lines give their value, or with a backslash that joins a line to the next one, which may be empty or a comment, keeps every line whole. A tag keeps its whole line, since a quoted value may hold the marks of a comment.
std::string Preprocessor::describeCode(const SourceFile& contents, const std::string& whole) {
    if (std::ranges::any_of(contents.lines, [](const SourceFile::Line& line) { return line.text.ends_with('\\') || line.text.find("__LINE__") != std::string::npos; })) {
        return whole;
    }

    std::string code;
    bool inComment = false;
    for (const SourceFile::Line& line : contents.lines) {
        std::string kept = CodeText::withoutComments(line.text, inComment);
        if (line.codeColumn == 0) {
            continue;
        }
        kept.erase(kept.find_last_not_of(" \t") + 1);
        code += std::format("{}\n", line.tag.empty() ? kept : line.text);
    }
    return code;
}

void Preprocessor::parseFile(int file, const std::filesystem::path& path, const SourceFile& contents) {
    std::optional<std::size_t> open;
    bool strayReported = false;
    for (const SourceFile::Line& line : contents.lines) {
        if (line.tag.empty()) {
            if (open && isLineDirective(line)) {
                error({file, line.number, line.codeColumn}, "The compiler gives every line of a stage its file and its number, so the source holds no \"#line\" directive. Remove it.");
            } else if (open) {
                sections[*open].items.push_back({.line = {.file = file, .number = line.number, .text = line.text}});
            } else if (line.codeColumn != 0 && !strayReported) {
                error({file, line.number, line.codeColumn}, "Code outside a stage or a block is never compiled. Move it into an \"@vs\", \"@fs\", \"@cs\" or \"@block\" section.");
                strayReported = true;
            }
            continue;
        }

        const std::string& tag = line.tag.front().text;
        const ShaderSource::Location location{file, line.number, line.tag.front().column};
        const bool opens = tag == "@vs" || tag == "@fs" || tag == "@cs" || tag == "@block";
        const bool outside = tag == "@include" || tag == "@program" || tag == "@feature" || tag == "@constant" || tag == "@switch" || tag == "@variants" || tag == "@attributes";
        const bool inside = tag == "@include_block" || tag == "@sample_type" || tag == "@sampler_type" || tag == "@property" || tag == "@requires";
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
            open = openSection(file, line, tag == "@vs" ? SectionKind::Vertex : tag == "@fs" ? SectionKind::Fragment : tag == "@cs" ? SectionKind::Compute : SectionKind::Block);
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
        } else if (tag == "@feature" || tag == "@constant") {
            addFeature(file, line);
        } else if (tag == "@switch") {
            addSwitch(file, line);
        } else if (tag == "@variants") {
            addVariants(file, line);
        } else if (tag == "@attributes") {
            addAttributes(file, line);
        } else if (tag == "@include_block") {
            if (checkArguments(file, line, 1) && checkName(file, line, line.tag[1])) {
                sections[*open].items.push_back({.block = line.tag[1].text, .location = {file, line.number, line.tag[1].column}});
            }
        } else if (tag == "@sample_type") {
            addSampleTag(file, line, *open);
        } else if (tag == "@property") {
            addPropertyTag(file, line, *open);
        } else if (tag == "@requires") {
            addRequirementTag(file, line, *open);
        } else {
            addSamplerTag(file, line, *open);
        }
    }

    if (open) {
        error(sections[*open].location, std::format("The {} has no \"@end\".", describe(sections[*open])));
    }
}

bool Preprocessor::isLineDirective(const SourceFile::Line& line) {
    if (line.codeColumn == 0) {
        return false;
    }
    const std::string_view code = std::string_view(line.text).substr(static_cast<std::size_t>(line.codeColumn - 1));
    const std::size_t word = code.starts_with('#') ? code.find_first_not_of(" \t", 1) : std::string_view::npos;
    return word != std::string_view::npos && CodeText::findWord(code, "line") == word;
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
    if (const auto read = visited.find(identity(*found)); read != visited.end()) {
        included[static_cast<std::size_t>(file)].push_back(read->second);
        return;
    }
    const std::optional<SourceFile> contents = SourceFile::read(*found);
    if (!contents) {
        error(location, std::format("The file \"{}\" cannot be read.", PathText::of(*found)));
        return;
    }
    included[static_cast<std::size_t>(file)].push_back(static_cast<int>(source.files.size()));
    addFile(*found, *contents);
}

// A render program names its vertex and its fragment stage, and a compute program its compute stage alone.
void Preprocessor::addProgram(int file, const SourceFile::Line& line) {
    const std::size_t given = line.tag.size() - 1;
    if (given != 2 && given != 3) {
        const SourceFile::Word& word = given < 2 ? line.tag.front() : line.tag[4];
        error({file, line.number, word.column}, std::string(usageOf("@program")));
        return;
    }
    bool named = true;
    for (std::size_t index = 1; index <= given; ++index) {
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
    ProgramTag program{.name = name, .location = {file, line.number, line.tag.front().column}};
    for (std::size_t index = 2; index <= given; ++index) {
        program.stages.push_back({.name = line.tag[index].text, .location = {file, line.number, line.tag[index].column}});
    }
    programTags.push_back(std::move(program));
}

void Preprocessor::addFeature(int file, const SourceFile::Line& line) {
    const std::string& tag = line.tag.front().text;
    const bool constant = tag == "@constant";
    const bool counted = constant ? line.tag.size() == 3 : line.tag.size() >= 3;
    if (!counted) {
        const SourceFile::Word& word = line.tag.size() < 3 ? line.tag.front() : line.tag[3];
        error({file, line.number, word.column}, std::string(usageOf(tag)));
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
    if (!checkFeatureName(name, location)) {
        return;
    }

    ShaderSource::Feature feature{.name = name, .location = location};
    if (constant) {
        feature.constant = line.tag[2].text;
    } else {
        for (std::size_t index = 2; index < line.tag.size(); ++index) {
            feature.defines.push_back(line.tag[index].text);
        }
    }
    source.features.push_back(std::move(feature));
}

void Preprocessor::addSwitch(int file, const SourceFile::Line& line) {
    if (!checkArguments(file, line, 2) || !checkName(file, line, line.tag[1]) || !checkName(file, line, line.tag[2])) {
        return;
    }
    const std::string& name = line.tag[1].text;
    const ShaderSource::Location location{file, line.number, line.tag[1].column};
    if (checkFeatureName(name, location)) {
        source.switches.push_back({.name = name, .constant = line.tag[2].text, .location = location});
    }
}

// The features and the switches of a source share one set of names and the ids of their constants.
bool Preprocessor::checkFeatureName(std::string_view name, const ShaderSource::Location& location) {
    const auto feature = std::ranges::find(source.features, name, &ShaderSource::Feature::name);
    if (feature != source.features.end()) {
        error(location, std::format("The feature \"{}\" is already declared {}.", name, describe(feature->location)));
        return false;
    }
    const auto part = std::ranges::find(source.switches, name, &ShaderSource::Switch::name);
    if (part != source.switches.end()) {
        error(location, std::format("The switch \"{}\" is already declared {}.", name, describe(part->location)));
        return false;
    }
    if (source.features.size() + source.switches.size() == Package::kMaxFeatures) {
        error(location, std::format("A source declares at most {} features and switches together.", Package::kMaxFeatures));
        return false;
    }
    return true;
}

// A tag that names the features of variants never takes a switch, which gives no variant.
std::string Preprocessor::describeMissing(const std::string& name) const {
    if (std::ranges::find(source.switches, name, &ShaderSource::Switch::name) != source.switches.end()) {
        return std::format("The name \"{}\" is a switch, which belongs to no variant. Declare it with \"@constant\" to give it variants, or leave it out here.", name);
    }
    return std::format("The feature \"{}\" is not declared. Declare it with \"@feature\", such as \"@feature {} HAYLEN_{}\".", name, name, upper(name));
}

// The name of a constant is a value of the code, so no feature defines it and the preprocessor never tests it, where it would always read it as undefined.
void Preprocessor::checkConstants() {
    std::vector<Constant> constants;
    for (const ShaderSource::Feature& feature : source.features) {
        if (!feature.constant.empty()) {
            constants.push_back({.name = feature.constant, .owner = std::format("feature \"{}\"", feature.name), .location = feature.location});
        }
    }
    for (const ShaderSource::Switch& part : source.switches) {
        constants.push_back({.name = part.constant, .owner = std::format("switch \"{}\"", part.name), .location = part.location});
    }

    for (const Constant& constant : constants) {
        for (const ShaderSource::Feature& feature : source.features) {
            if (std::ranges::find(feature.defines, constant.name) != feature.defines.end()) {
                error(constant.location, std::format("The constant \"{}\" of the {} takes a name that the feature \"{}\" already gives its variants.", constant.name, constant.owner, feature.name));
            }
        }
        for (const Constant& other : constants) {
            if (&other != &constant && other.name == constant.name) {
                error(constant.location, std::format("The constant \"{}\" of the {} takes a name that the {} already takes.", constant.name, constant.owner, other.owner));
            }
        }
        for (const Section& section : sections) {
            for (const Item& item : section.items) {
                const std::optional<std::size_t> column = findConditionName(item.line.text, constant.name);
                if (column) {
                    error({item.line.file, item.line.number, static_cast<int>(*column) + 1}, std::format("The constant \"{}\" of the {} is a boolean that the code reads, which the preprocessor never sees. Test it with \"if ({})\".", constant.name, constant.owner, constant.name));
                }
            }
        }
    }
}

// The place of the name in a directive of the preprocessor that tests a condition, "#if", "#ifdef", "#ifndef" or "#elif", where it stands as a whole word.
std::optional<std::size_t> Preprocessor::findConditionName(std::string_view text, std::string_view name) {
    const std::size_t start = text.find_first_not_of(" \t");
    if (start == std::string_view::npos || text[start] != '#') {
        return std::nullopt;
    }
    const std::size_t directive = text.find_first_not_of(" \t", start + 1);
    if (directive == std::string_view::npos || !(text.substr(directive).starts_with("if") || text.substr(directive).starts_with("elif"))) {
        return std::nullopt;
    }
    return CodeText::findWord(text, name, directive);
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
                        error(tag.location, describeMissing(name));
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

void Preprocessor::addAttributes(int file, const SourceFile::Line& line) {
    const ShaderSource::Location location{file, line.number, line.tag.front().column};
    if (line.tag.size() < 2) {
        error(location, std::string(usageOf("@attributes")));
        return;
    }
    if (attributesTag) {
        error(location, std::format("The attributes of the vertices are already named {}.", describe(attributesTag->location)));
        return;
    }

    AttributesTag tag{.location = location};
    for (std::size_t index = 1; index < line.tag.size(); ++index) {
        if (checkName(file, line, line.tag[index])) {
            tag.features.emplace_back(line.tag[index].text, ShaderSource::Location{file, line.number, line.tag[index].column});
        }
    }
    attributesTag = std::move(tag);
}

// The files that the tag stands for are its own and every one that it includes, itself or through others.
void Preprocessor::resolveAttributes() {
    if (!attributesTag) {
        return;
    }
    for (const auto& [name, location] : attributesTag->features) {
        const auto found = std::ranges::find(source.features, name, &ShaderSource::Feature::name);
        if (found == source.features.end()) {
            error(location, describeMissing(name));
            continue;
        }
        source.attributes.features |= std::uint64_t{1} << (found - source.features.begin());
    }

    std::vector<int> open = {attributesTag->location.file};
    while (!open.empty()) {
        const int file = open.back();
        open.pop_back();
        if (source.attributes.library.insert(file).second) {
            const std::vector<int>& files = included[static_cast<std::size_t>(file)];
            open.insert(open.end(), files.begin(), files.end());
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

void Preprocessor::addRequirementTag(int file, const SourceFile::Line& line, std::size_t section) {
    if (line.tag.size() != 2 && line.tag.size() != 3) {
        const SourceFile::Word& word = line.tag.size() < 2 ? line.tag.front() : line.tag[3];
        error({file, line.number, word.column}, std::string(usageOf("@requires")));
        return;
    }
    const std::optional<Package::Requirement> requirement = Package::requirementFromName(line.tag[1].text);
    if (!requirement) {
        error({file, line.number, line.tag[1].column}, std::format("The requirement \"{}\" does not exist. The requirements are {}.", line.tag[1].text, Names::quoted(Package::kRequirementNames, "and")));
        return;
    }
    ShaderSource::RequirementTag tag{.requirement = *requirement, .location = {file, line.number, line.tag[1].column}};

    // A requirement with a feature applies only to the variants that take the feature, such as the view index of the variants that draw two views.
    if (line.tag.size() == 3) {
        const SourceFile::Word& word = line.tag[2];
        tag.featureLocation = {file, line.number, word.column};
        if (!word.text.starts_with(kRequirementFeature) || !Names::isIdentifier(std::string_view(word.text).substr(kRequirementFeature.size()))) {
            error(tag.featureLocation, std::string(usageOf("@requires")));
            return;
        }
        tag.feature = word.text.substr(kRequirementFeature.size());
    }
    sections[section].requirementTags.push_back(std::move(tag));
}

void Preprocessor::resolveRequirementFeatures() {
    for (Section& section : sections) {
        for (ShaderSource::RequirementTag& tag : section.requirementTags) {
            if (tag.feature.empty()) {
                continue;
            }
            const auto found = std::ranges::find(source.features, tag.feature, &ShaderSource::Feature::name);
            if (found == source.features.end()) {
                error(tag.featureLocation, describeMissing(tag.feature));
                continue;
            }
            tag.featureBit = std::uint64_t{1} << static_cast<std::size_t>(found - source.features.begin());
        }
    }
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

        const Package::Stage kind = section.kind == SectionKind::Vertex ? Package::Stage::Vertex : section.kind == SectionKind::Fragment ? Package::Stage::Fragment : Package::Stage::Compute;
        ShaderSource::Stage stage{.name = section.name, .kind = kind, .location = section.location};
        std::vector<std::string> chain;
        expand(index, stage, chain);
        readFrames(stage);
        checkTags(stage);
        source.stages.push_back(std::move(stage));
    }
}

void Preprocessor::expand(std::size_t index, ShaderSource::Stage& stage, std::vector<std::string>& chain) {
    const Section& section = sections[index];
    stage.sampleTags.insert(stage.sampleTags.end(), section.sampleTags.begin(), section.sampleTags.end());
    stage.samplerTags.insert(stage.samplerTags.end(), section.samplerTags.begin(), section.samplerTags.end());
    stage.propertyTags.insert(stage.propertyTags.end(), section.propertyTags.begin(), section.propertyTags.end());
    stage.requirementTags.insert(stage.requirementTags.end(), section.requirementTags.begin(), section.requirementTags.end());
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

// A stream frame is declared on a line of its own, and the stage reads it only through "haylen_sampleFrame", which takes it as its first argument, so every target lowers the declaration and the reads to the textures, the block and the sampling that its devices bind.
void Preprocessor::readFrames(ShaderSource::Stage& stage) {
    bool inComment = false;
    std::vector<std::string> code;
    for (std::size_t index = 0; index < stage.lines.size(); ++index) {
        const ShaderSource::Line& line = stage.lines[index];
        code.push_back(CodeText::withoutComments(line.text, inComment));
        const std::optional<std::size_t> type = CodeText::findWord(code.back(), FrameLowering::kType);
        if (!type) {
            continue;
        }

        std::smatch match;
        if (!std::regex_match(code.back(), match, kFrameDeclaration)) {
            error({line.file, line.number, static_cast<int>(*type) + 1}, std::string(kFrameUsage));
            continue;
        }
        const ShaderSource::Frame frame{
            .name = match[4].str(),
            .texture = std::stoi(match[1].str()),
            .chroma = std::stoi(match[2].str()),
            .conversion = std::stoi(match[3].str()),
            .line = index,
            .location = {line.file, line.number, static_cast<int>(match.position(4)) + 1},
        };
        if (std::ranges::find(stage.frames, frame.name, &ShaderSource::Frame::name) != stage.frames.end()) {
            error(frame.location, std::format("The {} stage \"{}\" already declares the frame \"{}\".", Package::stageName(stage.kind), stage.name, frame.name));
            continue;
        }
        checkFrame(frame);
        stage.frames.push_back(frame);
    }
    checkFrameReads(stage, code);
}

void Preprocessor::checkFrame(const ShaderSource::Frame& frame) {
    if (frame.texture >= Package::kTextureSlots || frame.chroma >= Package::kTextureSlots) {
        error(frame.location, std::format("The frame \"{}\" binds its textures to {} and {}, but textures bind from 0 to {}.", frame.name, frame.texture, frame.chroma, Package::kTextureSlots - 1));
    }
    if (frame.chroma == frame.texture) {
        error(frame.location, std::format("The frame \"{}\" binds its texture and the texture of its chroma to the same slot {}. Give the chroma a slot of its own.", frame.name, frame.texture));
    }
    if (frame.conversion >= Package::kBlockSlots) {
        error(frame.location, std::format("The frame \"{}\" binds its conversion block to {}, but uniform blocks bind from 0 to {}.", frame.name, frame.conversion, Package::kBlockSlots - 1));
    }
}

// Every place of the name of a frame outside the lines that declare frames is the first argument of a read, which stands right after "haylen_sampleFrame(" on the same line.
void Preprocessor::checkFrameReads(const ShaderSource::Stage& stage, const std::vector<std::string>& code) {
    for (const ShaderSource::Frame& frame : stage.frames) {
        for (std::size_t index = 0; index < code.size(); ++index) {
            if (CodeText::hasWord(code[index], FrameLowering::kType)) {
                continue;
            }
            const std::string_view text = code[index];
            for (std::optional<std::size_t> place = CodeText::findWord(text, frame.name); place; place = CodeText::findWord(text, frame.name, *place + frame.name.size())) {
                const std::string_view before = text.substr(0, *place);
                const std::size_t open = before.find_last_not_of(" \t");
                const bool read = open != std::string_view::npos && before[open] == '(' && CodeText::endsWithWord(before.substr(0, open), FrameLowering::kRead);
                if (!read) {
                    const ShaderSource::Line& line = stage.lines[index];
                    error({line.file, line.number, static_cast<int>(*place) + 1}, std::format("The frame \"{}\" is read only through \"{}\", which takes it as its first argument, such as \"{}({}, {}_sampler, uv)\".", frame.name, FrameLowering::kRead, FrameLowering::kRead, frame.name, frame.name));
                }
            }
        }
    }
}

void Preprocessor::checkTags(const ShaderSource::Stage& stage) {
    // Metal and WebGPU run subgroup functions only in fragment and compute stages, and a pass of two views gives the view index only to the vertex stage, which hands it on to the fragment stage as an output, while only a fragment stage draws a pixel whose colors it reads.
    for (const ShaderSource::RequirementTag& tag : stage.requirementTags) {
        if (tag.requirement == Package::Requirement::Subgroups && stage.kind == Package::Stage::Vertex) {
            error(tag.location, std::format("The vertex stage \"{}\" requires \"subgroups\", but only fragment and compute stages run subgroup functions.", stage.name));
        }
        if (tag.requirement == Package::Requirement::Multiview && stage.kind != Package::Stage::Vertex) {
            error(tag.location, std::format("The {} stage \"{}\" requires \"multiview\", but only vertex stages read the view index. Read \"gl_ViewIndex\" in the vertex stage and hand it to the fragment stage as a \"flat\" output.", Package::stageName(stage.kind), stage.name));
        }
        if (tag.requirement == Package::Requirement::TileRead && stage.kind != Package::Stage::Fragment) {
            error(tag.location, std::format("The {} stage \"{}\" requires \"tileread\", but only fragment stages read the colors of the pass.", Package::stageName(stage.kind), stage.name));
        }
    }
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
        if (tag.stages.size() == 1) {
            const std::optional<std::size_t> compute = resolveStage(tag.stages[0], Package::Stage::Compute, "the only stage of \"@program\"");
            if (compute) {
                source.programs.push_back({.name = tag.name, .location = tag.location, .kind = Package::Kind::Compute, .compute = *compute});
            }
            continue;
        }

        const std::optional<std::size_t> vertex = resolveStage(tag.stages[0], Package::Stage::Vertex, "the second name of \"@program\"");
        const std::optional<std::size_t> fragment = resolveStage(tag.stages[1], Package::Stage::Fragment, "the third name of \"@program\"");
        if (vertex && fragment) {
            source.programs.push_back({.name = tag.name, .location = tag.location, .vertex = *vertex, .fragment = *fragment});
        }
    }
}

std::optional<std::size_t> Preprocessor::resolveStage(const StageName& stage, Package::Stage kind, std::string_view place) {
    const auto found = std::ranges::find(source.stages, stage.name, &ShaderSource::Stage::name);
    if (found == source.stages.end()) {
        error(stage.location, std::format("There is no stage named \"{}\".", stage.name));
        return std::nullopt;
    }
    if (found->kind != kind) {
        error(stage.location, std::format("The stage \"{}\" is a {} stage, but {} is the {} stage.", stage.name, Package::stageName(found->kind), place, Package::stageName(kind)));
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

// A file inside the folder of the input takes its path from that folder, and one outside it the path from the include folder that holds it. A name that another file already took gives way to the path from the folder of the input with its steps up, and then to the whole path, which no other file has, so no two files share a name.
std::string Preprocessor::nameFile(const std::filesystem::path& path) const {
    const std::filesystem::path file = std::filesystem::absolute(path).lexically_normal();
    const std::filesystem::path relative = file.lexically_relative(std::filesystem::absolute(root).lexically_normal());
    std::filesystem::path preferred = relative;
    if (relative.empty() || *relative.begin() == "..") {
        for (const std::filesystem::path& folder : includes) {
            const std::filesystem::path inside = file.lexically_relative(std::filesystem::absolute(folder).lexically_normal());
            if (!inside.empty() && *inside.begin() != "..") {
                preferred = inside;
                break;
            }
        }
    }

    for (const std::filesystem::path& candidate : {preferred, relative}) {
        const std::string text = PathText::of(candidate);
        if (!text.empty() && std::ranges::find(source.names, text) == source.names.end()) {
            return text;
        }
    }
    return PathText::of(file);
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
    case SectionKind::Compute:
        return "compute stage";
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
    if (tag == "@cs") {
        return "The tag \"@cs\" takes the name of the compute stage, such as \"@cs blur_cs\".";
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
        return "The tag \"@program\" takes the name of the program and its vertex and fragment stages, such as \"@program sprite sprite_vs sprite_fs\", or its compute stage, such as \"@program blur blur_cs\".";
    }
    if (tag == "@feature") {
        return "The tag \"@feature\" takes the name of a feature and the defines it compiles with, such as \"@feature shadows HAYLEN_SHADOWS\".";
    }
    if (tag == "@constant") {
        return "The tag \"@constant\" takes the name of a feature and the name of the boolean constant that the code reads, true in the variants that take the feature, such as \"@constant fog HAYLEN_FOG\".";
    }
    if (tag == "@switch") {
        return "The tag \"@switch\" takes the name of a part of the code and the name of the boolean constant that guards it, false in the programs that leave the part out, such as \"@switch detail HAYLEN_DETAIL\".";
    }
    if (tag == "@variants") {
        return "The tag \"@variants\" takes a program, or \"*\" for every program without variants of its own, and the groups of features of its variants, such as \"@variants mesh [lit] (uv|maps)\".";
    }
    if (tag == "@attributes") {
        return "The tag \"@attributes\" takes the features of the attributes that a mesh may lack, each with a vertex input of the name of the feature, such as \"@attributes color tangent\".";
    }
    if (tag == "@sample_type") {
        return "The tag \"@sample_type\" takes a texture and its sample type, such as \"@sample_type shadow_texture unfilterable_float\".";
    }
    if (tag == "@sampler_type") {
        return "The tag \"@sampler_type\" takes a sampler and its type, such as \"@sampler_type shadow_sampler nonfiltering\".";
    }
    if (tag == "@requires") {
        return "The tag \"@requires\" takes a requirement of the stage, such as \"@requires subgroups\", and the feature of the variants that it applies to when it does not apply to every variant, such as \"@requires multiview feature=stereo\".";
    }
    return "The tag \"@property\" takes a member of a uniform block or a texture and its attributes, such as \"@property glow range=0,8 unit=m group=Glow\".";
}

} // namespace haylen::shaderc
