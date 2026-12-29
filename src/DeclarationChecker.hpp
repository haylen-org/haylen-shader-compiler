#pragma once

#include <array>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "Declarations.hpp"
#include "ShaderSource.hpp"
#include "haylen/shaderc/Diagnostic.hpp"

namespace haylen::shaderc {

// Checks the declarations of the stages of a program against the language, against the tags of the stages and against each other.
class DeclarationChecker {
  public:
    // OpenGL ES 3.0 and WebGL2 guarantee 4 draw buffers, and every GPU device of Haylen draws into at most 4 color targets.
    static constexpr int kMaxColorOutputs = 4;

    // The sizes of a workgroup in each dimension and the invocations of a workgroup that OpenGL ES 3.1 and Vulkan guarantee every device, the fewest of the graphics APIs with compute stages.
    static constexpr std::array<int, 3> kMaxWorkgroupSize = {128, 128, 64};
    static constexpr int kMaxWorkgroupInvocations = 128;

    // Checks the declarations of the stages of a program, in the order of `ShaderSource::Program::getStages`.
    static void check(const std::vector<const Declarations*>& stages, const ShaderSource::Program& program, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);

    // Checks the locations that the color outputs of the fragment stage took against the color targets that every device draws into.
    static void checkColorOutputs(const Declarations& fragment, const ShaderSource::Program& program, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);

    // Reports every storage buffer that a stage of the target "glsl300es", which has none, declares.
    static void checkPortable(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);

    // Reports every tile input that a stage declares in a variant whose requirements lack `TileRead`.
    static void checkTileReads(const Declarations& declarations, unsigned requirements, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);

    // Checks a property of a stage against the types of the members of its uniform blocks, by their names, and whether a texture of the stage has its name, across every variant of the stage.
    static void checkProperty(const ShaderSource::PropertyTag& tag, const ShaderSource::Stage& stage, const std::map<std::string, std::string>& members, bool texture, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);

  private:
    // A binding of the program, for the check that no two declarations of one kind share it, with the stage that declares it and, for a uniform block, its members as the source writes them, since both stages of a render program share a block that they declare the same way.
    struct Binding {
        int slot = 0;
        std::string name;
        ShaderSource::Location location;
        Package::Stage stage = Package::Stage::Vertex;
        std::string members;
    };

    struct Slots {
        std::vector<Binding> blocks;
        std::vector<Binding> storageBuffers;
        std::vector<Binding> textures;
        std::vector<Binding> samplers;
        std::vector<Binding> images;
        std::vector<Binding> tileInputs;
    };

    static const std::array<std::string_view, 9> kMemberTypes;
    static const std::array<std::string_view, 13> kStorageMemberTypes;
    static const std::array<std::string_view, 6> kTextureTypes;
    static const std::array<std::string_view, 3> kImageTypes;
    static const std::array<std::string_view, 2> kTileInputTypes;
    static const std::array<std::string_view, 3> kReadWriteFormats;

    static void checkStage(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, Slots& slots, std::vector<Diagnostic>& diagnostics);
    static void checkBlock(const Declarations::Block& block, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkStorageBuffer(const Declarations::StorageBuffer& buffer, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkImage(const Declarations::Image& image, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkTileInput(const Declarations::TileInput& input, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkWorkgroup(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkTags(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    [[nodiscard]] static bool checkBinding(std::string_view kind, const std::string& name, int binding, int slots, const ShaderSource::Location& location, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkUnique(std::string_view kind, const std::vector<Binding>& bindings, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkSharedBlocks(const std::vector<Binding>& blocks, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    [[nodiscard]] static std::string describeMembers(const Declarations::Block& block);
};

} // namespace haylen::shaderc
