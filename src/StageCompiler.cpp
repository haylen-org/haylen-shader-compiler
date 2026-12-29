#include "StageCompiler.hpp"

#include <format>
#include <map>
#include <set>
#include <utility>

#include <SPIRV/GlslangToSpv.h>
#include <glslang/MachineIndependent/localintermediate.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>

#include "DeclarationReader.hpp"
#include "GlslangLog.hpp"
#include "LoopRewriter.hpp"
#include "SpirvLines.hpp"
#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

// The rules that glslang checks a stage by, those of SPIR-V and of Vulkan, with the column of every error.
class StageCompiler::Rules {
  public:
    static constexpr auto kMessages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules | EShMsgDisplayErrorColumn);
};

// Writes the assigned locations into every symbol of the inputs and outputs of a stage, which SPIR-V then decorates with them, and turns the outputs that the next stage never declares into private variables, so the interfaces of both stages hold the same variables in the order of their locations.
class StageCompiler::InterfaceWriter : public glslang::TIntermTraverser {
  public:
    InterfaceWriter(std::map<long long, int> locationsOfIds, std::set<long long> unreadIds) : glslang::TIntermTraverser(true, false, false, false, true), locations(std::move(locationsOfIds)), unread(std::move(unreadIds)) {}

    void visitSymbol(glslang::TIntermSymbol* symbol) override {
        glslang::TQualifier& qualifier = symbol->getWritableType().getQualifier();
        if (unread.contains(symbol->getId())) {
            qualifier.storage = glslang::EvqGlobal;
            qualifier.invariant = false;
            qualifier.clearInterstage();
            qualifier.clearInterstageLayout();
            return;
        }
        const auto found = locations.find(symbol->getId());
        if (found != locations.end()) {
            qualifier.layoutLocation = static_cast<unsigned int>(found->second) & glslang::TQualifier::layoutLocationEnd;
        }
    }

  private:
    std::map<long long, int> locations;
    std::set<long long> unread;
};

// The shaders and programs of glslang point the thread at their own pools of memory and leave it pointing there once they are gone, so every compilation points it back at the pool of the thread when it ends.
class StageCompiler::PoolReset {
  public:
    PoolReset() = default;
    PoolReset(const PoolReset&) = delete;
    PoolReset& operator=(const PoolReset&) = delete;

    ~PoolReset() {
        glslang::SetThreadPoolAllocator(nullptr);
    }
};

void StageCompiler::initializeProcess() {
    glslang::InitializeProcess();
}

void StageCompiler::finalizeProcess() {
    glslang::FinalizeProcess();
}

StageCode StageCompiler::preprocess(const ShaderSource& source, const StageText& text, const StageForm& form) {
    const PoolReset reset;
    const std::unique_ptr<glslang::TShader> shader = makeShader(source.stages[form.stage].kind);
    const char* code = text.getCode(form).c_str();
    const std::string preamble = text.makePreamble(form);
    configure(*shader, &code, preamble, form);
    std::string preprocessed;
    glslang::TShader::ForbidIncluder includer;
    if (!shader->preprocess(GetDefaultResources(), kGlslVersion, ENoProfile, false, false, Rules::kMessages, &preprocessed, includer)) {
        return StageCode::refused(source.stages[form.stage].lines.size());
    }
    return StageCode(preprocessed);
}

StageCompiler::Declared StageCompiler::declare(const ShaderSource& source, const StageText& text, const StageForm& form, bool sourceMap, const Predict& predict, std::optional<std::pair<Interface, Compiled>>& compiled) {
    const PoolReset reset;
    const ShaderSource::Stage& stage = source.stages[form.stage];
    const std::unique_ptr<glslang::TShader> shader = makeShader(stage.kind);
    Declared declared;
    declared.parsed = parse(*shader, text, form, source, declared.errors);
    if (!declared.parsed) {
        return declared;
    }
    declared.leavesLoops = LoopRewriter::finds(*shader->getIntermediate());
    declared.declarations = DeclarationReader::read(*shader->getIntermediate(), stage, source, declared.errors);

    const std::optional<Interface> assigned = declared.errors.empty() ? predict(declared) : std::nullopt;
    if (assigned) {
        Compiled written{.declarations = declared.declarations};
        writeInterface(*shader, written.declarations, *assigned);
        try {
            written.words = generate(*shader, stage, source, sourceMap);
            compiled = {*assigned, std::move(written)};
        } catch (const CompileError&) {
            compiled.reset();
        }
    }
    return declared;
}

StageCompiler::Compiled StageCompiler::compile(const ShaderSource& source, const StageText& text, const StageForm& form, const Interface& assigned, bool sourceMap) {
    const PoolReset reset;
    const ShaderSource::Stage& stage = source.stages[form.stage];
    const std::unique_ptr<glslang::TShader> shader = makeShader(stage.kind);
    std::vector<Diagnostic> diagnostics;
    if (!parse(*shader, text, form, source, diagnostics)) {
        throw CompileError(std::move(diagnostics));
    }

    // A shader rewrites its tree right after it parsed, while the pool of memory of the thread is its own.
    if (form.rewritesLoops) {
        LoopRewriter::rewrite(*shader->getIntermediate());
    }
    Compiled compiled{.declarations = DeclarationReader::read(*shader->getIntermediate(), stage, source, diagnostics)};
    writeInterface(*shader, compiled.declarations, assigned);
    compiled.words = generate(*shader, stage, source, sourceMap);
    if (!diagnostics.empty()) {
        throw CompileError(std::move(diagnostics));
    }
    return compiled;
}

std::unique_ptr<glslang::TShader> StageCompiler::makeShader(Package::Stage kind) {
    switch (kind) {
    case Package::Stage::Vertex:
        return std::make_unique<glslang::TShader>(EShLangVertex);
    case Package::Stage::Fragment:
        return std::make_unique<glslang::TShader>(EShLangFragment);
    case Package::Stage::Compute:
        break;
    }
    return std::make_unique<glslang::TShader>(EShLangCompute);
}

// The shader reads the code and the preamble while it parses, so both outlive it.
void StageCompiler::configure(glslang::TShader& shader, const char* const* code, const std::string& preamble, const StageForm& form) {
    const EShLanguage language = shader.getStage();
    shader.setStrings(code, 1);
    shader.setPreamble(preamble.c_str());
    shader.setEntryPoint("main");
    shader.setEnvInput(glslang::EShSourceGlsl, language, glslang::EShClientVulkan, 100);
    // The subgroup functions of SPIR-V are part of SPIR-V 1.3, which Vulkan 1.1 reads, and a stage without them stays in SPIR-V 1.0.
    const bool subgroups = (form.requirements & Package::requirementBit(Package::Requirement::Subgroups)) != 0;
    shader.setEnvClient(glslang::EShClientVulkan, subgroups ? glslang::EShTargetVulkan_1_1 : glslang::EShTargetVulkan_1_0);
    shader.setEnvTarget(glslang::EShTargetSpv, subgroups ? glslang::EShTargetSpv_1_3 : glslang::EShTargetSpv_1_0);

    // The compiler assigns the locations that the source leaves out once both stages are parsed, and the declaration nodes of debug information give it the place of every declaration.
    shader.setAutoMapLocations(true);
    shader.setDebugInfo(true);
}

bool StageCompiler::parse(glslang::TShader& shader, const StageText& text, const StageForm& form, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    const char* code = text.getCode(form).c_str();
    const std::string preamble = text.makePreamble(form);
    configure(shader, &code, preamble, form);
    if (shader.parse(GetDefaultResources(), kGlslVersion, false, Rules::kMessages)) {
        return true;
    }

    const ShaderSource::Stage& stage = source.stages[form.stage];
    std::vector<Diagnostic> found = GlslangLog::parse(shader.getInfoLog(), stage, source);
    if (found.empty()) {
        found.push_back(source.diagnose(stage.location, std::format("The {} stage \"{}\" does not compile.", Package::stageName(stage.kind), stage.name)));
    }
    diagnostics.insert(diagnostics.end(), found.begin(), found.end());
    return false;
}

// Direct3D links the stages by the order of their variables, so a vertex output that the fragment stage skips would shift every input after it, and becomes a private variable instead.
void StageCompiler::writeInterface(glslang::TShader& shader, Declarations& declarations, const Interface& assigned) {
    std::map<long long, int> locations;
    std::set<long long> unread;
    const auto collect = [&locations, &unread](std::vector<Declarations::Variable>& variables, const std::vector<int>& taken) {
        for (std::size_t place = 0; place < variables.size(); ++place) {
            if (taken[place] == Interface::kUnread) {
                unread.insert(variables[place].id);
            } else {
                variables[place].assignedLocation = taken[place];
                locations.emplace(variables[place].id, taken[place]);
            }
        }
    };
    collect(declarations.inputs, assigned.inputs);
    collect(declarations.outputs, assigned.outputs);
    InterfaceWriter writer(std::move(locations), std::move(unread));
    shader.getIntermediate()->getTreeRoot()->traverse(&writer);
}

std::vector<std::uint32_t> StageCompiler::generate(glslang::TShader& shader, const ShaderSource::Stage& stage, const ShaderSource& source, bool sourceMap) {
    const PoolReset reset;
    glslang::TProgram program;
    program.addShader(&shader);
    if (!program.link(Rules::kMessages)) {
        std::vector<Diagnostic> found = GlslangLog::parse(program.getInfoLog(), stage, source);
        if (found.empty()) {
            found.push_back(source.diagnose(stage.location, std::format("The {} stage \"{}\" does not link.", Package::stageName(stage.kind), stage.name)));
        }
        throw CompileError(std::move(found));
    }

    // The debug information of SPIR-V gives every instruction its line. The text of the stage that glslang adds to it leaves the module, which takes the text of the source once it is finished.
    glslang::SpvOptions options;
    options.disableOptimizer = true;
    options.generateDebugInfo = sourceMap;
    std::vector<std::uint32_t> words;
    glslang::GlslangToSpv(*program.getIntermediate(shader.getStage()), words, &options);
    return sourceMap ? SpirvLines::removeText(words) : words;
}

spv_target_env StageCompiler::getEnvironment(const std::vector<std::uint32_t>& words) noexcept {
    return words.size() > 1 && words[1] >= kSpirv13 ? SPV_ENV_VULKAN_1_1 : SPV_ENV_VULKAN_1_0;
}

} // namespace haylen::shaderc
