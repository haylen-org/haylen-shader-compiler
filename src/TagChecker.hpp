#pragma once

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "Declarations.hpp"
#include "ShaderSource.hpp"
#include "haylen/shaderc/Diagnostic.hpp"

namespace haylen::shaderc {

// Checks the tags of the stages of a source against what the stages declare in the variants that compile them.
class TagChecker {
  public:
    explicit TagChecker(const ShaderSource& checked);

    // Adds what a form of a stage declares.
    void add(std::size_t stage, const Declarations& declarations);

    // A tag holds once any form of its stage declares the texture or sampler it names, or once a line of its stage declares it in code that no variant compiles, such as a texture of a feature that the variants of the source never take. A stage that no variant compiles is not checked.
    void check(std::vector<Diagnostic>& errors) const;

  private:
    // Whether any variant compiles a stage, the names of its textures and samplers and the members of its uniform blocks with their types.
    struct Stage {
        bool compiled = false;
        std::set<std::string> textures;
        std::set<std::string> samplers;
        std::map<std::string, std::string> members;
    };

    const ShaderSource& source;
    std::vector<Stage> stages;

    [[nodiscard]] bool declaresInCode(std::size_t stage, std::string_view name) const;
};

} // namespace haylen::shaderc
