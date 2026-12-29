#pragma once

#include <compare>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <spirv-tools/libspirv.h>

#include "Declarations.hpp"
#include "ShaderSource.hpp"
#include "StageCode.hpp"
#include "StageForm.hpp"
#include "StageText.hpp"
#include "haylen/shaderc/Diagnostic.hpp"
#include "haylen/shaderc/Package.hpp"

namespace glslang {
class TShader;
} // namespace glslang

namespace haylen::shaderc {

// Compiles the stages of a source into SPIR-V with glslang, one form of a stage at a time: `preprocess` gives the code of a form, `declare` tells what it declares, which `ProgramLinker` joins with the other stage of its program, and `compile` writes the SPIR-V of a form with the interface that the link gives it. The lines of the SPIR-V are the numbers of `StageText`.
class StageCompiler {
  public:
    // What a form of a stage declares, whether it holds a "continue" or a "return" inside a loop, and the errors of its code. A stage that does not parse declares nothing. The declarations that the stage cache kept name no places, since a change that they survive may have moved them.
    struct Declared {
        Declarations declarations;
        std::vector<Diagnostic> errors;
        bool parsed = false;
        bool leavesLoops = false;
        bool kept = false;
    };

    // The locations of the inputs and of the outputs of a stage in the order of its declarations, `kUnread` for a vertex output that the fragment stage never declares, which stays inside the vertex stage.
    struct Interface {
        static constexpr int kUnread = -1;

        std::vector<int> inputs;
        std::vector<int> outputs;

        friend auto operator<=>(const Interface&, const Interface&) = default;
    };

    // The SPIR-V of a stage as glslang wrote it, with every resource it declares, which the reflection reads and `StageMaker` makes the code of the targets from, and its declarations with their locations.
    struct Compiled {
        std::vector<std::uint32_t> words;
        Declarations declarations;
    };

    // Gives the interface that the link will most likely give a form by what it declares, or nothing to leave its compilation for later.
    using Predict = std::function<std::optional<Interface>(const Declared&)>;

    // Sets up glslang for the process, once for every call to `finalizeProcess`.
    static void initializeProcess();
    static void finalizeProcess();

    // The environment of SPIR-V that the optimizer runs a module in, Vulkan 1.1 for a module of SPIR-V 1.3 and Vulkan 1.0 for one of SPIR-V 1.0.
    [[nodiscard]] static spv_target_env getEnvironment(const std::vector<std::uint32_t>& words) noexcept;

    // Returns the code of a form after its preprocessor, which `StageCode::refused` gives for a form that the preprocessor refuses.
    [[nodiscard]] static StageCode preprocess(const ShaderSource& source, const StageText& text, const StageForm& form);

    // Returns what a form of a stage declares, with the errors of its code and of its declarations. A form without errors that `predict` gives an interface also compiles with it from the same parse, which leaves nothing in `compiled` when that fails, so the compilation of the form reports why.
    [[nodiscard]] static Declared declare(const ShaderSource& source, const StageText& text, const StageForm& form, bool sourceMap, const Predict& predict, std::optional<std::pair<Interface, Compiled>>& compiled);

    // Compiles a form of a stage whose declarations hold no error, each constant a specialization constant whose id is the bit of its feature when the form asks for it and otherwise the value of the variant, with every "continue" and every "return" inside a loop rewritten when the form asks for it, as `LoopRewriter` does, with its stream frames as `FrameLowering` lowers them, and with the line of every instruction in the SPIR-V when `sourceMap` asks for them. Throws `CompileError`.
    [[nodiscard]] static Compiled compile(const ShaderSource& source, const StageText& text, const StageForm& form, const Interface& assigned, bool sourceMap);

  private:
    static constexpr std::uint32_t kSpirv13 = 0x00010300;
    static constexpr int kGlslVersion = 450;

    class InterfaceWriter;
    class PoolReset;
    class Rules;

    [[nodiscard]] static std::unique_ptr<glslang::TShader> makeShader(Package::Stage kind);
    static void configure(glslang::TShader& shader, const char* const* code, const std::string& preamble, const StageForm& form);
    [[nodiscard]] static bool parse(glslang::TShader& shader, const StageText& text, const StageForm& form, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);
    static void writeInterface(glslang::TShader& shader, Declarations& declarations, const Interface& assigned);
    [[nodiscard]] static std::vector<std::uint32_t> generate(glslang::TShader& shader, const ShaderSource::Stage& stage, const ShaderSource& source, bool sourceMap);
};

} // namespace haylen::shaderc
