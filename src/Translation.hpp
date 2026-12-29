#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "ShaderSource.hpp"
#include "SpirvLines.hpp"
#include "StageCache.hpp"
#include "haylen/shaderc/CompileError.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// What the translators of the targets share: the stage they translate, the parts of the code of a program that the translation of one of its stages reads and the error of a stage that a target cannot translate.
class Translation {
  public:
    // A stage that a target translates: its place in the stages of the source, the bits of its requirements in the variant and its SPIR-V without the code that changes no output of the stage, which the `StagePool` of the compilation keeps.
    struct Stage {
        std::size_t stage = 0;
        unsigned requirements = 0;
        const std::vector<std::uint32_t>* words = nullptr;
    };

    // The code of a program for a target: its layout with the bindings of the target.
    [[nodiscard]] static Package::Code bind(std::shared_ptr<const Package::Layout> layout, Package::Target target);

    // The version of the language that both stages of a program take, which only the GLSL targets choose by the program, and 0 for the other targets.
    [[nodiscard]] static std::uint32_t chooseVersion(const Package::Code& code) noexcept;

    // Translates a stage of a program for the target of its view, which `view` gives, into the version of the language of the program where the target has versions, and returns its code with the entry point and the profile in the function. The SPIR-V of the targets keeps its names only with `sourceMap`, as the other binary targets keep their debug information. Throws `CompileError`.
    [[nodiscard]] static std::string translate(const Stage& stage, const Package::Code& view, std::uint32_t version, bool sourceMap, Package::Function& function, const ShaderSource& source);

    // Gives what `translate` gives, from the stage cache when it keeps the translation. Throws `CompileError`, and `std::runtime_error` when the cache cannot be written.
    [[nodiscard]] static std::string take(const Stage& stage, const Package::Code& view, std::uint32_t version, bool sourceMap, Package::Function& function, const ShaderSource& source, const StageCache& cache);

    // Gives the lines of the translation of a stage their files and lines, which the SPIR-V, Metal and HLSL targets name and the others leave out.
    [[nodiscard]] static std::string restoreLines(std::string text, const std::vector<SpirvLines::Place>& places, Package::Target target, const ShaderSource& source, std::size_t stage);

    // The parts of the code of a program that the translation of one of its stages reads: the target, the textures and stream frames of the stage and the bindings of the slots that the stage declares. Every slot of a kind belongs to one declaration of a program, so the stage translates the same way in every program whose code gives those slots the same bindings.
    [[nodiscard]] static Package::Code view(const Package::Code& code, Package::Stage stage);

    // The error of a target that cannot translate a stage, with the reason that the library gives.
    [[nodiscard]] static CompileError fail(const ShaderSource& source, const ShaderSource::Stage& stage, Package::Target target, std::string_view library, std::string_view reason);

  private:
    [[nodiscard]] static StageCache::Bytes describe(const Stage& stage, const Package::Code& view, std::uint32_t version, bool sourceMap);
    static void keep(const std::map<int, Package::Binding>& bindings, int slot, std::map<int, Package::Binding>& kept);
};

} // namespace haylen::shaderc
