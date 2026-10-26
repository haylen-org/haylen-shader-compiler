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

// Checks the declarations of the two stages of a program against the language, against the tags of the stages and against each other.
class DeclarationChecker {
  public:
    // OpenGL ES 3.0 and WebGL2 guarantee 4 draw buffers, and every GPU device of Haylen draws into at most 4 color targets.
    static constexpr int kMaxColorOutputs = 4;

    static void check(const Declarations& vertex, const Declarations& fragment, const ShaderSource::Program& program, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);

    // Checks the locations that the color outputs of the fragment stage took against the color targets that every device draws into.
    static void checkColorOutputs(const Declarations& fragment, const ShaderSource::Program& program, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);

    // Checks a property of a stage against the types of the members of its uniform blocks, by their names, and whether a texture of the stage has its name, across every variant of the stage.
    static void checkProperty(const ShaderSource::PropertyTag& tag, const ShaderSource::Stage& stage, const std::map<std::string, std::string>& members, bool texture, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);

  private:
    // A binding of the program, for the check that no two declarations of one kind share it.
    struct Binding {
        int slot = 0;
        std::string name;
        ShaderSource::Location location;
    };

    struct Slots {
        std::vector<Binding> blocks;
        std::vector<Binding> storageBuffers;
        std::vector<Binding> textures;
        std::vector<Binding> samplers;
    };

    static const std::array<std::string_view, 9> kMemberTypes;
    static const std::array<std::string_view, 13> kStorageMemberTypes;
    static const std::array<std::string_view, 6> kTextureTypes;

    static void checkStage(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, Slots& slots, std::vector<Diagnostic>& diagnostics);
    static void checkBlock(const Declarations::Block& block, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkStorageBuffer(const Declarations::StorageBuffer& buffer, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkTags(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    [[nodiscard]] static bool checkBinding(std::string_view kind, const std::string& name, int binding, int slots, const ShaderSource::Location& location, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void checkUnique(std::string_view kind, const std::vector<Binding>& bindings, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
};

} // namespace haylen::shaderc
