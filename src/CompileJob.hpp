#pragma once

#include <cstdint>
#include <string>

#include "ShaderSource.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// One variant of a program to compile, under the name and the key it takes in the package, with the features that the name shows and the requirements of its stages.
struct CompileJob {
    std::string name;
    const ShaderSource::Program* program = nullptr;
    std::uint64_t key = 0;
    std::uint64_t shown = 0;
    unsigned requirements = 0;

    [[nodiscard]] bool runs(Package::Target target) const noexcept {
        return Package::runs(program->kind, requirements, target);
    }
};

} // namespace haylen::shaderc
