#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ShaderSource.hpp"
#include "haylen/shaderc/Diagnostic.hpp"

namespace haylen::shaderc {

// Expands the "@variants" tags of a source into the variants that compile: every program with variants of its own or of "*" once for every pick of its groups, and every other program once under its own name with the key 0.
class VariantExpander {
  public:
    struct Variant {
        std::string name;
        std::size_t program = 0;
        std::uint64_t key = 0;
        std::vector<std::string> defines;
    };

    // Throws `CompileError` with every variant that two tags declare.
    [[nodiscard]] static std::vector<Variant> expand(const ShaderSource& source);

  private:
    // A pick of the groups so far: the bits of every feature it takes and of the features its name shows.
    struct Pick {
        std::uint64_t key = 0;
        std::uint64_t shown = 0;
    };

    [[nodiscard]] static std::vector<Pick> pick(const ShaderSource::Variants& variants);
    [[nodiscard]] static Variant describe(const ShaderSource& source, std::size_t program, const Pick& pick);
};

} // namespace haylen::shaderc
