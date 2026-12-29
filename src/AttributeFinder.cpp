#include "AttributeFinder.hpp"

#include <algorithm>
#include <bit>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "CodeText.hpp"
#include "ProgramLinker.hpp"
#include "ReadFinder.hpp"
#include "StageFormChooser.hpp"
#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

AttributeFinder::AttributeFinder(const ShaderSource& compiled, const std::vector<Package::Target>& compiledTargets, const StageMaker& stageMaker, ThreadPool& threadPool) : source(compiled), targets(compiledTargets), maker(stageMaker), pool(threadPool) {}

std::uint64_t AttributeFinder::find(const std::vector<CompileJob>& jobs, std::uint64_t known) const {
    std::vector<Probe> probes;
    for (const ShaderSource::Program& program : source.programs) {
        if (program.kind == Package::Kind::Render) {
            addProbes(program, jobs, known, probes);
        }
    }

    std::vector<std::uint64_t> found(probes.size());
    pool.run(probes.size(), [this, &probes, &found](std::size_t index) { found[index] = look(probes[index]); });
    std::uint64_t read = 0;
    for (const std::uint64_t attributes : found) {
        read |= attributes;
    }
    return read;
}

// The code of the shader itself differs between variants only by the features that it tests, so of the variants that agree on them the one with the most features stands for all: the library calls the code from the most places there.
void AttributeFinder::addProbes(const ShaderSource::Program& program, const std::vector<CompileJob>& jobs, std::uint64_t known, std::vector<Probe>& probes) const {
    std::uint64_t held = 0;
    for (const CompileJob& job : jobs) {
        held |= job.program == &program ? job.key : 0;
    }
    const std::uint64_t missing = source.attributes.features & ~known & ~held;
    if (missing == 0) {
        return;
    }

    const std::uint64_t tested = findTested(program);
    std::map<std::uint64_t, std::uint64_t> widest;
    for (const CompileJob& job : jobs) {
        if (job.program != &program || findTarget(program, job.key | missing) == nullptr) {
            continue;
        }
        const auto [found, added] = widest.try_emplace(job.key & tested, job.key);
        if (!added && std::popcount(job.key) > std::popcount(found->second)) {
            found->second = job.key;
        }
    }
    for (const auto& [group, key] : widest) {
        probes.push_back({.program = &program, .key = key | missing, .attributes = missing});
    }
}

// The bits of the features whose defines or constants the lines outside the library name.
std::uint64_t AttributeFinder::findTested(const ShaderSource::Program& program) const {
    std::uint64_t tested = 0;
    for (const std::size_t stage : program.getStages()) {
        bool inComment = false;
        for (const ShaderSource::Line& line : source.stages[stage].lines) {
            const std::string code = CodeText::withoutComments(line.text, inComment);
            if (source.attributes.library.contains(line.file)) {
                continue;
            }
            for (std::size_t feature = 0; feature < source.features.size(); ++feature) {
                const ShaderSource::Feature& named = source.features[feature];
                const bool names = named.constant.empty() ? std::ranges::any_of(named.defines, [&code](const std::string& define) { return CodeText::hasWord(code, define); }) : CodeText::hasWord(code, named.constant);
                tested |= names ? std::uint64_t{1} << feature : 0;
            }
        }
    }
    return tested;
}

const Package::Target* AttributeFinder::findTarget(const ShaderSource::Program& program, std::uint64_t key) const {
    const unsigned requirements = source.getRequirements(program, key);
    const auto found = std::ranges::find_if(targets, [&program, requirements](Package::Target target) { return Package::runs(program.kind, requirements, target); });
    return found == targets.end() ? nullptr : &*found;
}

// Code that does not compile with the attributes never drew with them, so it reads none of them.
std::uint64_t AttributeFinder::look(const Probe& probe) const {
    const Package::Target target = *findTarget(*probe.program, probe.key);
    const Stage vertex = declare(probe.program->vertex, probe.key, target);
    const Stage fragment = declare(probe.program->fragment, probe.key, target);
    std::vector<Diagnostic> errors;
    const std::vector<StageCompiler::Interface> interfaces = ProgramLinker::link(*probe.program, {&vertex.declared, &fragment.declared}, source, errors);
    if (!errors.empty()) {
        return 0;
    }

    ReadFinder::Locations inputs;
    try {
        const ReadFinder::Locations varyings = ReadFinder::findInputs(maker.make(fragment.form, fragment.code, interfaces[1]).words);
        inputs = ReadFinder::findInputs(maker.make(vertex.form, vertex.code, interfaces[0]).words, &varyings);
    } catch (const CompileError&) {
        return 0;
    }

    std::uint64_t read = 0;
    const std::vector<Declarations::Variable>& declared = vertex.declared.declarations.inputs;
    for (std::size_t input = 0; input < declared.size(); ++input) {
        const auto feature = std::ranges::find(source.features, declared[input].name, &ShaderSource::Feature::name);
        if (feature != source.features.end() && inputs.contains(interfaces[0].inputs[input])) {
            read |= std::uint64_t{1} << (feature - source.features.begin());
        }
    }
    return read & probe.attributes;
}

AttributeFinder::Stage AttributeFinder::declare(std::size_t stage, std::uint64_t key, Package::Target target) const {
    const StageForm form = StageFormChooser(source, key).choose(stage, key, target);
    StageCode code = maker.preprocess(form);
    std::optional<std::pair<StageCompiler::Interface, StageMaker::Made>> compiled;
    StageCompiler::Declared declared = maker.declare(form, code, [](const StageCompiler::Declared&) { return std::nullopt; }, compiled);
    return {.form = form, .code = std::move(code), .declared = std::move(declared)};
}

} // namespace haylen::shaderc
