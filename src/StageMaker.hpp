#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "ReadFinder.hpp"
#include "ShaderSource.hpp"
#include "StageCache.hpp"
#include "StageCode.hpp"
#include "StageCompiler.hpp"
#include "StageForm.hpp"
#include "StageText.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Makes the stages of a source with `StageCompiler` and keeps what they gave in the stage cache by the code of `StageCode`, so a stage whose code did not change never parses again, wherever a change moved its lines.
class StageMaker {
  public:
    // A finished stage: its SPIR-V without the code that changes no output, which every target translates, whose lines are the numbers of its `StageCode`, the members of the uniform blocks and storage buffers that it reads, which `ReadFinder` finds, and its reflection.
    struct Made {
        std::vector<std::uint32_t> words;
        ReadFinder::Reads reads;
        Package::Layout layout;
    };

    StageMaker(const ShaderSource& compiled, bool writesSourceMap, const StageCache& stageCache);

    [[nodiscard]] StageCode preprocess(const StageForm& form) const;

    // Returns what a form declares, from the cache when it holds it. A form that parses also makes its stage from the same parse with the interface that `predict` gives, when that succeeds.
    [[nodiscard]] StageCompiler::Declared declare(const StageForm& form, const StageCode& code, const StageCompiler::Predict& predict, std::optional<std::pair<StageCompiler::Interface, Made>>& made) const;

    // Returns what a form declares from its source alone, with the places of its declarations.
    [[nodiscard]] StageCompiler::Declared declareAgain(const StageForm& form) const;

    // Makes the stage of a form with the interface that the link gives it, from the cache when it holds it. Throws `CompileError`, and `std::runtime_error` when the optimizer refuses the stage or the cache cannot be written.
    [[nodiscard]] Made make(const StageForm& form, const StageCode& code, const StageCompiler::Interface& assigned) const;

  private:
    static constexpr std::size_t kHeaderWords = 5;
    static constexpr std::uint32_t kImageTexelPointerOpcode = 60;
    static constexpr std::uint32_t kLoadOpcode = 61;
    static constexpr std::uint32_t kArrayLengthOpcode = 68;
    static constexpr std::uint32_t kDecorateOpcode = 71;
    static constexpr std::uint32_t kImageReadOpcode = 98;
    static constexpr std::uint32_t kBuiltInDecoration = 11;
    static constexpr std::uint32_t kSampleIdBuiltIn = 18;
    static constexpr std::uint32_t kSampleOperand = 0x40;

    const ShaderSource& source;
    StageText text;
    bool sourceMap = false;
    const StageCache& cache;

    [[nodiscard]] StageCache::Bytes describe(const StageForm& form, const StageCode& code) const;
    [[nodiscard]] StageCache::Bytes describe(const StageForm& form, const StageCode& code, const StageCompiler::Interface& assigned) const;
    [[nodiscard]] Made finish(const StageForm& form, const StageCode& code, const StageCompiler::Compiled& compiled) const;
    void checkInstructions(const std::vector<std::uint32_t>& words, const ShaderSource::Stage& stage) const;
    [[nodiscard]] static std::vector<std::uint32_t> trim(const std::vector<std::uint32_t>& words, bool foldsBranches);
    [[nodiscard]] static std::vector<std::uint32_t> eliminateDeadCode(const std::vector<std::uint32_t>& words, bool foldsBranches);
    [[nodiscard]] static StageCache::Bytes write(const Made& made);
    [[nodiscard]] static Made read(const StageCache::Bytes& bytes);
};

} // namespace haylen::shaderc
