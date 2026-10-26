#pragma once

#include <vector>

#include "Declarations.hpp"
#include "ShaderSource.hpp"
#include "StageCompiler.hpp"
#include "haylen/shaderc/Diagnostic.hpp"

namespace haylen::shaderc {

// Joins the stages of a program by what they declare: checks their declarations against each other, gives the inputs and the outputs between them their locations, and keeps inside the vertex stage the outputs that the fragment stage never declares.
class ProgramLinker {
  public:
    // Returns the interface of each stage of a program, in the order of `ShaderSource::Program::getStages`, and adds the errors of the stages and of the program.
    [[nodiscard]] static std::vector<StageCompiler::Interface> link(const ShaderSource::Program& program, const std::vector<const StageCompiler::Declared*>& stages, const ShaderSource& source, std::vector<Diagnostic>& diagnostics);

  private:
    [[nodiscard]] static StageCompiler::Interface describe(const Declarations& declarations);
};

} // namespace haylen::shaderc
