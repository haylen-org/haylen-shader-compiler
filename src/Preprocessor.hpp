#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ShaderSource.hpp"
#include "SourceFile.hpp"
#include "VariantsParser.hpp"
#include "haylen/shaderc/Diagnostic.hpp"

namespace haylen::shaderc {

// Reads the tags of a source and of the files it includes into its stages and programs.
class Preprocessor {
  public:
    explicit Preprocessor(std::vector<std::filesystem::path> folders);

    // Throws `CompileError` with every error of the tags. A material graph, a file with the extension `.materialgraph`, reads as the surface shader that `MaterialGraphWriter` writes from it.
    [[nodiscard]] ShaderSource run(const std::filesystem::path& input);

  private:
    enum class SectionKind { Vertex, Fragment, Compute, Block };

    // A line of code of a section, or the block that an "@include_block" tag names.
    struct Item {
        ShaderSource::Line line;
        std::string block;
        ShaderSource::Location location;
    };

    // A stage or a block as its file writes it. A section whose name is wrong or taken has no name and never compiles.
    struct Section {
        std::string name;
        SectionKind kind = SectionKind::Block;
        ShaderSource::Location location;
        std::vector<Item> items;
        std::vector<ShaderSource::SampleTag> sampleTags;
        std::vector<ShaderSource::SamplerTag> samplerTags;
        std::vector<ShaderSource::PropertyTag> propertyTags;
        std::vector<ShaderSource::RequirementTag> requirementTags;
    };

    // A stage that a "@program" tag names, at the place of its name.
    struct StageName {
        std::string name;
        ShaderSource::Location location;
    };

    // A "@program" tag with the vertex and the fragment stage of a render program or the compute stage of a compute program.
    struct ProgramTag {
        std::string name;
        ShaderSource::Location location;
        std::vector<StageName> stages;
    };

    // A "@variants" tag before its features resolve, which they do once every file is read, since a file may name features that a file it includes declares.
    struct VariantsTag {
        std::string program;
        ShaderSource::Location location;
        std::vector<VariantsParser::Group> groups;
    };

    // An "@attributes" tag before its features resolve, which they do once every file is read.
    struct AttributesTag {
        ShaderSource::Location location;
        std::vector<std::pair<std::string, ShaderSource::Location>> features;
    };

    // The boolean constant of a feature or a switch, with the words that name its owner in a message.
    struct Constant {
        std::string name;
        std::string owner;
        ShaderSource::Location location;
    };

    static constexpr std::string_view kGraphExtension = ".materialgraph";
    static constexpr std::string_view kRequirementFeature = "feature=";
    static constexpr std::string_view kFrameUsage = "A stream frame is declared on a line of its own with the slots of its texture, of the texture of its chroma and of its conversion block, such as \"layout(binding = 4, chroma = 5, conversion = 3) uniform textureFrame video;\".";
    static const std::regex kFrameDeclaration;
    static const std::array<std::string_view, 17> kTags;
    static const std::array<std::string_view, 5> kAttributes;

    std::vector<std::filesystem::path> includes;
    std::filesystem::path root;
    ShaderSource source;
    std::vector<Section> sections;
    std::vector<ProgramTag> programTags;
    std::vector<VariantsTag> variantsTags;
    std::optional<AttributesTag> attributesTag;
    std::map<std::filesystem::path, int> visited;
    std::vector<std::vector<int>> included;
    std::vector<Diagnostic> diagnostics;

    void addFile(const std::filesystem::path& path, const SourceFile& contents);
    [[nodiscard]] static std::string describeCode(const SourceFile& contents, const std::string& whole);
    void parseFile(int file, const std::filesystem::path& path, const SourceFile& contents);
    [[nodiscard]] std::size_t openSection(int file, const SourceFile::Line& line, SectionKind kind);
    void includeFile(int file, const std::filesystem::path& from, const SourceFile::Line& line);
    void addProgram(int file, const SourceFile::Line& line);
    void addFeature(int file, const SourceFile::Line& line);
    void addSwitch(int file, const SourceFile::Line& line);
    [[nodiscard]] bool checkFeatureName(std::string_view name, const ShaderSource::Location& location);
    void addVariants(int file, const SourceFile::Line& line);
    void resolveVariants();
    void addAttributes(int file, const SourceFile::Line& line);
    void resolveAttributes();
    void addSampleTag(int file, const SourceFile::Line& line, std::size_t section);
    void addSamplerTag(int file, const SourceFile::Line& line, std::size_t section);
    void addPropertyTag(int file, const SourceFile::Line& line, std::size_t section);
    void addRequirementTag(int file, const SourceFile::Line& line, std::size_t section);
    void resolveRequirementFeatures();
    [[nodiscard]] std::string describeMissing(const std::string& name) const;
    void checkConstants();
    [[nodiscard]] static std::optional<std::size_t> findConditionName(std::string_view text, std::string_view name);
    bool readAttribute(const ShaderSource::Location& location, std::string_view attribute, std::string_view value, Package::Property& property);
    void collectProperties();
    void expandStages();
    void expand(std::size_t index, ShaderSource::Stage& stage, std::vector<std::string>& chain);
    void readFrames(ShaderSource::Stage& stage);
    void checkFrame(const ShaderSource::Frame& frame);
    void checkFrameReads(const ShaderSource::Stage& stage, const std::vector<std::string>& code);
    void checkTags(const ShaderSource::Stage& stage);
    void resolvePrograms();
    [[nodiscard]] std::optional<std::size_t> resolveStage(const StageName& stage, Package::Stage kind, std::string_view place);

    bool checkArguments(int file, const SourceFile::Line& line, std::size_t count);
    bool checkName(int file, const SourceFile::Line& line, const SourceFile::Word& word);
    [[nodiscard]] std::optional<std::filesystem::path> resolve(const std::filesystem::path& from, const std::filesystem::path& path) const;
    [[nodiscard]] std::string nameFile(const std::filesystem::path& path) const;
    [[nodiscard]] std::optional<std::size_t> findSection(std::string_view name, bool block) const;
    [[nodiscard]] std::string describe(const Section& section) const;
    [[nodiscard]] std::string describe(const ShaderSource::Location& location) const;
    void error(const ShaderSource::Location& location, std::string message);

    [[nodiscard]] static bool isLineDirective(const SourceFile::Line& line);
    [[nodiscard]] static std::string upper(std::string_view value);
    [[nodiscard]] static std::vector<std::string> splitList(std::string_view value);
    [[nodiscard]] static std::filesystem::path identity(const std::filesystem::path& path);
    [[nodiscard]] static std::string_view kindName(SectionKind kind) noexcept;
    [[nodiscard]] static std::string_view usageOf(std::string_view tag) noexcept;
    [[nodiscard]] SourceFile readGraph(const std::filesystem::path& input);
};

} // namespace haylen::shaderc
