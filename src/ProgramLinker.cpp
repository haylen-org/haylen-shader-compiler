#include "ProgramLinker.hpp"

#include <algorithm>
#include <cstddef>

#include "DeclarationChecker.hpp"
#include "LocationAssigner.hpp"

namespace haylen::shaderc {

std::vector<StageCompiler::Interface> ProgramLinker::link(const ShaderSource::Program& program, const std::vector<const StageCompiler::Declared*>& stages, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    // The declarations of a stage say nothing while the code of another one does not parse, so the errors of that code come alone.
    const bool parsed = std::ranges::all_of(stages, &StageCompiler::Declared::parsed);
    std::vector<const Declarations*> declarations;
    for (const StageCompiler::Declared* stage : stages) {
        if (stage->parsed == parsed) {
            diagnostics.insert(diagnostics.end(), stage->errors.begin(), stage->errors.end());
        }
        declarations.push_back(&stage->declarations);
    }
    if (!parsed) {
        return {};
    }
    DeclarationChecker::check(declarations, program, source, diagnostics);
    if (program.kind == Package::Kind::Compute) {
        return {StageCompiler::Interface{}};
    }

    Declarations vertex{.inputs = declarations[0]->inputs, .outputs = declarations[0]->outputs};
    Declarations fragment{.inputs = declarations[1]->inputs, .outputs = declarations[1]->outputs};
    LocationAssigner::assign(vertex, fragment, source, diagnostics);
    DeclarationChecker::checkColorOutputs(fragment, program, source, diagnostics);
    std::vector<StageCompiler::Interface> interfaces = {describe(vertex), describe(fragment)};
    for (std::size_t place = 0; place < vertex.outputs.size(); ++place) {
        if (std::ranges::find(fragment.inputs, vertex.outputs[place].name, &Declarations::Variable::name) == fragment.inputs.end()) {
            interfaces[0].outputs[place] = StageCompiler::Interface::kUnread;
        }
    }
    return interfaces;
}

StageCompiler::Interface ProgramLinker::describe(const Declarations& declarations) {
    StageCompiler::Interface described;
    for (const Declarations::Variable& input : declarations.inputs) {
        described.inputs.push_back(input.assignedLocation);
    }
    for (const Declarations::Variable& output : declarations.outputs) {
        described.outputs.push_back(output.assignedLocation);
    }
    return described;
}

} // namespace haylen::shaderc
