#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>

#include "FrameLowering.hpp"
#include "ShaderSource.hpp"
#include "StageForm.hpp"

namespace haylen::shaderc {

// The code of the stages of a source as glslang reads it. The lines of a stage take the numbers 1, 2 and so on, whichever files they come from, so what glslang writes for a stage never depends on the files and the lines of the source, and `ShaderSource::Stage::locate` gives the place of a number.
class StageText {
  public:
    explicit StageText(const ShaderSource& rendered);

    // The code of the stage of a form, which the forms that differ only in their features share.
    [[nodiscard]] const std::string& getCode(const StageForm& form) const;

    // What stands in front of the code: the extensions, the defines and the constants of the form.
    [[nodiscard]] std::string makePreamble(const StageForm& form) const;

    // Whether the code of the form reads the value of a constant instead of a specialization constant.
    [[nodiscard]] bool compilesValues(const StageForm& form) const noexcept;

    // The code of a stage with a "#line" directive wherever its lines leave the order of their file, which the source map of SPIR-V keeps for people to read.
    [[nodiscard]] static std::string describe(const ShaderSource& source, const ShaderSource::Stage& stage, FrameLowering::Form frames);

  private:
    const ShaderSource& source;
    std::map<std::pair<std::size_t, FrameLowering::Form>, std::string> codes;

    [[nodiscard]] static std::string render(const ShaderSource::Stage& stage, FrameLowering::Form frames);
    [[nodiscard]] static std::string lineOf(const ShaderSource::Stage& stage, std::size_t index, FrameLowering::Form frames);
    [[nodiscard]] std::string makeConstants(const StageForm& form) const;
    [[nodiscard]] static std::string specialize(int id, std::string_view name);
};

} // namespace haylen::shaderc
