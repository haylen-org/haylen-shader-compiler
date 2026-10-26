#include "haylen/shaderc/Compiler.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

#include "GlslTranslator.hpp"
#include "HlslTranslator.hpp"
#include "MetalLibraryCompiler.hpp"
#include "MetalTranslator.hpp"
#include "PathText.hpp"
#include "PortTranslator.hpp"
#include "Preprocessor.hpp"
#include "Reflector.hpp"
#include "ShaderSource.hpp"
#include "SpirvTranslator.hpp"
#include "StageCompiler.hpp"
#include "ThreadPool.hpp"
#include "Translation.hpp"
#include "VariantExpander.hpp"
#include "WgslTranslator.hpp"
#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

// One variant of a program to compile under the name and the key it takes in the package, with the defines of its features.
struct Compiler::Job {
    std::string name;
    const ShaderSource::Program* program = nullptr;
    std::uint64_t key = 0;
    std::vector<std::string> defines;
};

// A compiled job with its reflection, or the errors that stopped it.
struct Compiler::Built {
    StageCompiler::Result compiled;
    Package::Program program;
    std::vector<Diagnostic> errors;
};

Compiler::Compiler() {
    StageCompiler::initializeProcess();
    WgslTranslator::initializeProcess();
}

Compiler::~Compiler() {
    StageCompiler::finalizeProcess();
}

Package Compiler::compile(const Options& options) const {
    checkOptions(options);
    const ShaderSource source = Preprocessor(options.includes).run(options.input);
    const std::vector<Job> jobs = makeJobs(source);
    const std::vector<Package::Target> targets = chooseTargets(options);
    ThreadPool pool(options.threads);

    std::vector<Built> built(jobs.size());
    // clang-format off
    pool.run(jobs.size(), [&](std::size_t index) {
        const Job& job = jobs[index];
        try {
            built[index].compiled = StageCompiler::compile(source, *job.program, job.defines);
            built[index].program = Reflector::reflect(job.name, built[index].compiled, *job.program, source);
        } catch (const CompileError& error) {
            built[index].errors = error.getDiagnostics();
        }
    });
    // clang-format on
    std::vector<Diagnostic> errors;
    for (const Built& entry : built) {
        errors.insert(errors.end(), entry.errors.begin(), entry.errors.end());
    }
    if (errors.empty()) {
        checkTags(source, jobs, built, errors);
    }
    if (!errors.empty()) {
        throw CompileError(std::move(errors));
    }

    // Every target translates every job, and each translation keeps its own place, so the package never depends on the order the threads finish in.
    std::vector<Translation> translations(jobs.size() * targets.size());
    std::vector<std::vector<Diagnostic>> failures(translations.size());
    // clang-format off
    pool.run(translations.size(), [&](std::size_t index) {
        const std::size_t job = index / targets.size();
        try {
            translations[index] = translate(built[job], jobs[job], source, targets[index % targets.size()]);
        } catch (const CompileError& error) {
            failures[index] = error.getDiagnostics();
        }
    });
    // clang-format on
    for (const std::vector<Diagnostic>& failure : failures) {
        errors.insert(errors.end(), failure.begin(), failure.end());
    }
    if (!errors.empty()) {
        throw CompileError(std::move(errors));
    }
    Package package = assemble(source, options.input, jobs, built, translations, targets.size(), options);
    MetalLibraryCompiler::compile(package, options.metalLibraries, pool);
    if (options.port) {
        PortTranslator::translate(package, *options.port, pool);
    }
    return package;
}

void Compiler::checkOptions(const Options& options) {
    std::set<Package::Target> targets;
    for (const Package::Target target : options.targets) {
        if (target == Package::Target::Port) {
            throw std::invalid_argument("The target \"port\" holds the code that the shader tool of a port writes, which \"--port-command\" runs.");
        }
        if (!targets.insert(target).second) {
            throw std::invalid_argument(std::format("The target \"{}\" is given twice.", Package::targetName(target)));
        }
    }

    if (options.port) {
        if (options.port->command.empty()) {
            throw std::invalid_argument("The shader tool of the port has no command.");
        }
        if (options.port->from == Package::Target::Port || (!targets.empty() && !targets.contains(options.port->from))) {
            throw std::invalid_argument(std::format("The shader tool of the port reads the target \"{}\", which needs to be among the targets that compile.", Package::targetName(options.port->from)));
        }
    }

    std::set<Package::Target> libraries;
    for (const MetalLibrary& library : options.metalLibraries) {
        const bool metal = library.target == Package::Target::MslMacos || library.target == Package::Target::MslIos || library.target == Package::Target::MslIosSimulator;
        if (!metal) {
            throw std::invalid_argument(std::format("The target \"{}\" has no Metal libraries. Only the targets \"msl-macos\", \"msl-ios\" and \"msl-ios-simulator\" compile them.", Package::targetName(library.target)));
        }
        if (!targets.empty() && !targets.contains(library.target)) {
            throw std::invalid_argument(std::format("The Metal library of the target \"{}\" needs that target among the targets that compile.", Package::targetName(library.target)));
        }
        if (!libraries.insert(library.target).second) {
            throw std::invalid_argument(std::format("The Metal library of the target \"{}\" is given twice.", Package::targetName(library.target)));
        }
    }
}

std::vector<Compiler::Job> Compiler::makeJobs(const ShaderSource& source) {
    if (source.programs.empty()) {
        throw CompileError(Diagnostic{.file = source.files.front(), .message = "The file declares no program. Declare one with \"@program\", such as \"@program sprite sprite_vs sprite_fs\"."});
    }

    std::vector<Job> jobs;
    for (VariantExpander::Variant& variant : VariantExpander::expand(source)) {
        jobs.push_back({.name = std::move(variant.name), .program = &source.programs[variant.program], .key = variant.key, .defines = std::move(variant.defines)});
    }
    return jobs;
}

std::vector<Package::Target> Compiler::chooseTargets(const Options& options) {
    // The package lists the targets in their own order, whichever order the options give them in.
    std::vector<Package::Target> targets;
    for (const Package::Target target : Package::kTargets) {
        if (options.targets.empty() || std::ranges::find(options.targets, target) != options.targets.end()) {
            targets.push_back(target);
        }
    }
    return targets;
}

void Compiler::checkTags(const ShaderSource& source, const std::vector<Job>& jobs, const std::vector<Built>& built, std::vector<Diagnostic>& errors) {
    // A tag holds once any variant of any program that compiles its stage declares the texture or sampler it names, or once a line of its stage declares it in code that no variant compiles, such as a texture of a feature that the variants of the source never take.
    std::vector<bool> compiled(source.stages.size());
    std::vector<std::set<std::string>> textures(source.stages.size());
    std::vector<std::set<std::string>> samplers(source.stages.size());
    for (std::size_t index = 0; index < jobs.size(); ++index) {
        const ShaderSource::Program& program = *jobs[index].program;
        for (const auto& [stage, declarations] : {std::pair(program.vertex, &built[index].compiled.vertexDeclarations), std::pair(program.fragment, &built[index].compiled.fragmentDeclarations)}) {
            compiled[stage] = true;
            for (const Declarations::Texture& texture : declarations->textures) {
                textures[stage].insert(texture.name);
            }
            for (const Declarations::Sampler& sampler : declarations->samplers) {
                samplers[stage].insert(sampler.name);
            }
        }
    }

    for (std::size_t index = 0; index < source.stages.size(); ++index) {
        if (!compiled[index]) {
            continue;
        }
        const ShaderSource::Stage& stage = source.stages[index];
        for (const ShaderSource::SampleTag& tag : stage.sampleTags) {
            if (!textures[index].contains(tag.texture) && !declaresInCode(source, index, tag.texture)) {
                errors.push_back(source.diagnose(tag.location, std::format("The {} stage \"{}\" declares no texture named \"{}\".", Package::stageName(stage.kind), stage.name, tag.texture)));
            }
        }
        for (const ShaderSource::SamplerTag& tag : stage.samplerTags) {
            if (!samplers[index].contains(tag.sampler) && !declaresInCode(source, index, tag.sampler)) {
                errors.push_back(source.diagnose(tag.location, std::format("The {} stage \"{}\" declares no sampler named \"{}\".", Package::stageName(stage.kind), stage.name, tag.sampler)));
            }
        }
    }
}

// A line of code declares a uniform of the name when, without its comments, it holds the word "uniform" and ends with the name and a semicolon, as a texture or a sampler declares itself on one line.
bool Compiler::declaresInCode(const ShaderSource& source, std::size_t stage, std::string_view name) {
    bool inComment = false;
    for (const ShaderSource::Line& line : source.stages[stage].lines) {
        const std::string code = withoutComments(line.text, inComment);
        const std::size_t end = code.find_last_not_of(" \t\r");
        if (end == std::string::npos || end == 0 || code[end] != ';') {
            continue;
        }

        const std::size_t last = code.find_last_not_of(" \t", end - 1);
        const std::size_t first = last == std::string::npos ? std::string::npos : code.find_last_not_of(kWordCharacters, last);
        const std::size_t begin = first == std::string::npos ? 0 : first + 1;
        const bool named = last != std::string::npos && std::string_view(code).substr(begin, last + 1 - begin) == name;
        if (named && hasWord(std::string_view(code).substr(0, begin), "uniform")) {
            return true;
        }
    }
    return false;
}

// The code of a line without its line comment and the parts inside block comments, which may open on an earlier line and close on a later one.
std::string Compiler::withoutComments(std::string_view text, bool& inComment) {
    std::string code;
    std::size_t index = 0;
    while (index < text.size()) {
        if (inComment) {
            const std::size_t close = text.find("*/", index);
            if (close == std::string_view::npos) {
                return code;
            }
            inComment = false;
            index = close + 2;
        } else if (text.substr(index, 2) == "//") {
            return code;
        } else if (text.substr(index, 2) == "/*") {
            inComment = true;
            index += 2;
            code += ' ';
        } else {
            code += text[index];
            ++index;
        }
    }
    return code;
}

bool Compiler::hasWord(std::string_view text, std::string_view word) {
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t first = text.find_first_of(kWordCharacters, start);
        if (first == std::string_view::npos) {
            return false;
        }
        const std::size_t last = std::min(text.find_first_not_of(kWordCharacters, first), text.size());
        if (text.substr(first, last - first) == word) {
            return true;
        }
        start = last;
    }
    return false;
}

Translation Compiler::translate(const Built& built, const Job& job, const ShaderSource& source, Package::Target target) {
    switch (target) {
    case Package::Target::MslMacos:
    case Package::Target::MslIos:
    case Package::Target::MslIosSimulator:
        return MetalTranslator::translate(built.program, built.compiled, source, *job.program, target);
    case Package::Target::Hlsl5:
        return HlslTranslator::translate(built.program, built.compiled, source, *job.program);
    case Package::Target::Glsl430:
    case Package::Target::Glsl300es:
        return GlslTranslator::translate(built.program, built.compiled, source, *job.program, target);
    case Package::Target::Wgsl:
        return WgslTranslator::translate(built.program, built.compiled, source, *job.program);
    case Package::Target::Spirv:
    // The options never name the target of a port, whose code the shader tool of the port writes after the translations.
    case Package::Target::Port:
        break;
    }
    return SpirvTranslator::translate(built.program, built.compiled);
}

Package Compiler::assemble(const ShaderSource& source, const std::filesystem::path& input, const std::vector<Job>& jobs, std::vector<Built>& built, std::vector<Translation>& translations, std::size_t targets, const Options& options) {
    Package package{.name = PathText::of(input.stem())};
    for (const ShaderSource::Feature& feature : source.features) {
        package.features.push_back({.name = feature.name, .defines = feature.defines});
    }

    // Every distinct code is listed once, in the order the programs and their targets first use it. A target with a Metal library keeps its codes apart, since the same Metal code compiles into another library for each target.
    std::map<std::pair<std::string, int>, int> indices;
    // clang-format off
    const auto intern = [&package, &indices, &options](std::string& text, Package::Target target) {
        const bool library = std::ranges::find(options.metalLibraries, target, &MetalLibrary::target) != options.metalLibraries.end();
        const std::pair<std::string, int> identity(text, library ? static_cast<int>(target) : -1);
        const auto [found, added] = indices.try_emplace(identity, static_cast<int>(package.sources.size()));
        if (added) {
            package.sources.push_back({.target = target, .code = std::move(text)});
        }
        return found->second;
    };
    // clang-format on

    for (std::size_t job = 0; job < built.size(); ++job) {
        Package::Program program = std::move(built[job].program);
        program.program = jobs[job].program->name;
        program.key = jobs[job].key;
        for (std::size_t target = 0; target < targets; ++target) {
            Translation& translation = translations[job * targets + target];
            translation.code.vertex.source = intern(translation.vertexSource, translation.code.target);
            translation.code.fragment.source = intern(translation.fragmentSource, translation.code.target);
            program.targets.push_back(std::move(translation.code));
        }
        package.programs.push_back(std::move(program));
    }

    // The codes of each target sit together in the order of the targets, so the chunks of a package hold the codes of one target each. Within a target the codes follow the smallest key of the variants that use them, so the variants with the same features share chunks and a tool that keeps the variants of some features decodes few chunks.
    std::vector<std::uint64_t> keys(package.sources.size(), ~std::uint64_t{0});
    for (const Package::Program& program : package.programs) {
        for (const Package::Code& code : program.targets) {
            for (const int used : {code.vertex.source, code.fragment.source}) {
                keys[static_cast<std::size_t>(used)] = std::min(keys[static_cast<std::size_t>(used)], program.key);
            }
        }
    }
    std::vector<int> order(package.sources.size());
    for (std::size_t index = 0; index < order.size(); ++index) {
        order[index] = static_cast<int>(index);
    }
    // clang-format off
    std::ranges::stable_sort(order, {}, [&package, &keys](int index) {
        return std::pair(static_cast<int>(package.sources[static_cast<std::size_t>(index)].target), keys[static_cast<std::size_t>(index)]);
    });
    // clang-format on
    std::vector<int> places(order.size());
    std::vector<Package::Source> sorted;
    sorted.reserve(order.size());
    for (std::size_t place = 0; place < order.size(); ++place) {
        places[static_cast<std::size_t>(order[place])] = static_cast<int>(place);
        sorted.push_back(std::move(package.sources[static_cast<std::size_t>(order[place])]));
    }
    package.sources = std::move(sorted);
    for (Package::Program& program : package.programs) {
        for (Package::Code& code : program.targets) {
            code.vertex.source = places[static_cast<std::size_t>(code.vertex.source)];
            code.fragment.source = places[static_cast<std::size_t>(code.fragment.source)];
        }
    }
    return package;
}

} // namespace haylen::shaderc
