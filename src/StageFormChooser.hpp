#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "ShaderSource.hpp"
#include "StageForm.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Chooses the form that each stage of a source compiles in for a variant and a target. A form holds only the features that the code of the stage names, since the others change nothing of it, and most features touch one stage alone.
class StageFormChooser {
  public:
    // The bits of `taken` are the features that at least one variant of the source takes.
    StageFormChooser(const ShaderSource& compiled, std::uint64_t taken);

    // The form of a stage in the variant of the key for the target, before any rewrite of its loops.
    [[nodiscard]] StageForm choose(std::size_t stage, std::uint64_t key, Package::Target target) const;

  private:
    // The bits of the features whose defines the code of a stage names, those of the features and the switches whose constants it names, and whether it names `HAYLEN_STORAGE_BUFFERS`.
    struct Names {
        std::uint64_t defines = 0;
        std::uint64_t constants = 0;
        bool storage = false;
    };

    const ShaderSource& source;
    std::uint64_t varying;
    std::uint64_t switches = 0;
    std::vector<Names> names;

    [[nodiscard]] Names findNames(const ShaderSource::Stage& stage) const;
    [[nodiscard]] static bool hasWord(const std::vector<std::string>& code, std::string_view word);
};

} // namespace haylen::shaderc
