#include "haylen/shaderc/Compiler.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <deque>
#include <format>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <utility>

#include "AttributeFinder.hpp"
#include "ByteWriter.hpp"
#include "CompileJob.hpp"
#include "DxilCompiler.hpp"
#include "HlslBytecodeCompiler.hpp"
#include "MetalLibraryCompiler.hpp"
#include "Names.hpp"
#include "PathText.hpp"
#include "PortTranslator.hpp"
#include "Preprocessor.hpp"
#include "ProgramBuilder.hpp"
#include "ShaderSource.hpp"
#include "SourcePool.hpp"
#include "StageCache.hpp"
#include "StageCompiler.hpp"
#include "StageMaker.hpp"
#include "StagePool.hpp"
#include "ThreadPool.hpp"
#include "Translation.hpp"
#include "TranslationPool.hpp"
#include "VariantExpander.hpp"
#include "VaryingPacker.hpp"
#include "WgslTranslator.hpp"
#include "haylen/shaderc/CompileError.hpp"
#include "haylen/shaderc/PackageReader.hpp"
#include "haylen/shaderc/PackageWriter.hpp"

namespace haylen::shaderc {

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
    const StageCache cache(options.cache);
    Package package = build(options, source, MetalLibraryCompiler(options.metalLibraries, options.sourceMap), cache);
    trim(cache, options.cacheSize, options.cacheOverflowed);
    return package;
}

// The shader tool of a port says nothing of its version, so the package that it writes into never stays in the cache.
std::vector<std::uint8_t> Compiler::compilePackage(const Options& options) const {
    checkOptions(options);
    const ShaderSource source = Preprocessor(options.includes).run(options.input);
    const MetalLibraryCompiler metal(options.metalLibraries, options.sourceMap);
    const StageCache cache(options.cache);
    const StageCache::Bytes key = describe(options, source, metal.getIdentity());
    if (!options.port) {
        if (std::optional<StageCache::Bytes> kept = cache.findPackage(key)) {
            return std::move(*kept);
        }
    }

    std::vector<std::uint8_t> bytes = PackageWriter::write(build(options, source, metal, cache), options.fastCompression ? PackageWriter::kFastLevel : PackageWriter::kStrongLevel);
    if (!options.port) {
        cache.keepPackage(key, bytes);
    }
    trim(cache, options.cacheSize, options.cacheOverflowed);
    return bytes;
}

std::vector<std::uint8_t> Compiler::addBytecode(const BytecodeOptions& options) const {
    const HlslBytecodeCompiler bytecode;
    const std::vector<std::uint8_t> input = PackageReader::readFile(options.input);
    const StageCache cache(options.cache);
    ByteWriter key;
    key.writeString(bytecode.getIdentity());
    key.writeByte(options.fastCompression ? 1 : 0);
    key.writeBytes(input);
    if (std::optional<StageCache::Bytes> kept = cache.findPackage(key.getBytes())) {
        return std::move(*kept);
    }

    Package package = PackageReader::read(input);
    ThreadPool pool(options.threads);
    bytecode.compile(package, cache, pool);
    std::vector<std::uint8_t> bytes = PackageWriter::write(package, options.fastCompression ? PackageWriter::kFastLevel : PackageWriter::kStrongLevel);
    cache.keepPackage(key.getBytes(), bytes);
    trim(cache, options.cacheSize, options.cacheOverflowed);
    return bytes;
}

void Compiler::trim(const StageCache& cache, std::uintmax_t size, const std::function<void(std::uintmax_t)>& overflowed) {
    const std::uintmax_t left = cache.shrink(size);
    if (left > size && overflowed) {
        overflowed(left);
    }
}

// Everything that decides the bytes of a package: the files that were read, whose lines and comments decide nothing without a source map, the name of the package, the targets, the features that stay out, the source map, the level of the compression and the Metal toolchain.
StageCache::Bytes Compiler::describe(const Options& options, const ShaderSource& source, std::string_view metal) {
    ByteWriter key;
    key.writeString(PathText::of(options.input.stem()));
    key.writeByte(options.sourceMap ? 1 : 0);
    key.writeByte(options.fastCompression ? 1 : 0);
    const std::vector<Package::Target> targets = chooseTargets(options);
    key.writeCount(targets.size(), 1);
    for (const Package::Target target : targets) {
        key.writeByte(static_cast<std::uint8_t>(target));
    }
    const std::set<std::string> without(options.without.begin(), options.without.end());
    key.writeCount(without.size(), 4);
    for (const std::string& feature : without) {
        key.writeString(feature);
    }
    for (const std::string_view text : {metal, std::string_view(options.sourceMap ? source.contents : source.code)}) {
        key.writeLong(text.size());
        key.writeBytes({reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
    }
    return std::move(key.getBytes());
}

Package Compiler::build(const Options& options, const ShaderSource& source, const MetalLibraryCompiler& metal, const StageCache& cache) {
    const std::vector<CompileJob> jobs = makeJobs(source, options.without);
    const std::vector<Package::Target> targets = chooseTargets(options);
    checkTargets(source, jobs, targets);
    ThreadPool pool(options.threads);

    SourcePool sources;
    std::vector<Package::Code> translated = translate(options, source, jobs, targets, sources, cache, pool);
    Package package = assemble(source, options.input, jobs, translated, sources.release(), targets);
    package.taken = findTaken(source);
    package.taken |= AttributeFinder(source, targets, StageMaker(source, false, cache), pool).find(jobs, package.taken);
    metal.compile(package, cache, pool);
    DxilCompiler::compile(package, source, options.sourceMap, cache, pool);
    if (options.port) {
        PortTranslator::translate(package, *options.port, pool);
    }
    return package;
}

// Compiles every job and translates it to the targets that run it, whose codes join the sources. The SPIR-V and everything else that only the translation reads leaves the memory with the call. Throws `CompileError` with every error of the jobs and of the targets.
std::vector<Package::Code> Compiler::translate(const Options& options, const ShaderSource& source, const std::vector<CompileJob>& jobs, const std::vector<Package::Target>& targets, SourcePool& sources, const StageCache& cache, ThreadPool& pool) {
    StagePool stages;
    const StageMaker maker(source, options.sourceMap, cache);
    std::vector<ProgramBuilder::Built> built = ProgramBuilder(source, targets, options.sourceMap, maker, stages, pool).build(jobs);

    // Every target that runs a job gives its program the bindings of the target and translates each stage once for all the variants with the same stage, and each variant keeps the places of the translations of its stages, so the package never depends on the order the threads finish in. The codes join the pool as they finish, so the same code of many variants takes memory once, and a job lets its programs go once its last target took its translation.
    std::vector<Package::Code> translated(jobs.size() * targets.size());
    std::vector<std::vector<std::pair<Package::Stage, std::size_t>>> numbers(translated.size());
    std::vector<std::vector<Diagnostic>> failures(translated.size());
    std::vector<std::atomic<std::size_t>> remaining(jobs.size());
    for (std::size_t job = 0; job < jobs.size(); ++job) {
        remaining[job] = static_cast<std::size_t>(std::ranges::count_if(targets, [&jobs, job](Package::Target target) { return jobs[job].runs(target); }));
    }
    TranslationPool translations;
    // clang-format off
    pool.run(translated.size(), [&](std::size_t index) {
        const std::size_t job = index / targets.size();
        const Package::Target target = targets[index % targets.size()];
        if (!jobs[job].runs(target)) {
            return;
        }
        const ProgramBuilder::Program& program = built[job].programs[built[job].places[index % targets.size()]];

        // OpenGL ES 3.0 runs a program only while its fragment inputs fit, which each variant checks under its own name.
        if (target == Package::Target::Glsl300es) {
            try {
                VaryingPacker::check(jobs[job].name, stages.getCode(program.stages.back().number).words, source, *jobs[job].program);
            } catch (const CompileError& error) {
                failures[index] = error.getDiagnostics();
            }
        }

        if (failures[index].empty()) {
            Package::Code code = Translation::bind(program.layout, target);
            const std::uint32_t version = Translation::chooseVersion(code);
            for (const TranslationPool::Stage& stage : program.stages) {
                const Package::Stage kind = source.stages[stage.place].kind;
                const Package::Code view = Translation::view(code, kind);
                const auto [number, result] = translations.add(stage, version, view);
                numbers[index].emplace_back(kind, number);
                if (result == nullptr) {
                    continue;
                }

                try {
                    const StagePool::Code compiled = stages.getCode(stage.number);
                    const Translation::Stage translating{.stage = stage.place, .requirements = stage.requirements, .words = &compiled.words};
                    std::string text = Translation::take(translating, view, version, options.sourceMap, result->function, source, cache);
                    if (options.sourceMap) {
                        text = Translation::restoreLines(std::move(text), compiled.places, target, source, stage.place);
                    }
                    result->function.source = static_cast<int>(sources.add(text, sourceGroup(target, options)));
                } catch (const CompileError& error) {
                    result->errors = error.getDiagnostics();
                }
            }
            translated[index] = std::move(code);
        }

        if (--remaining[job] == 0) {
            built[job].programs = {};
        }
    });
    // clang-format on
    std::vector<Diagnostic> errors;
    for (std::size_t index = 0; index < translated.size(); ++index) {
        for (const auto& [kind, number] : numbers[index]) {
            const TranslationPool::Result& result = translations.get(number);
            translated[index].getFunction(kind) = result.function;
            failures[index].insert(failures[index].end(), result.errors.begin(), result.errors.end());
        }
        errors.insert(errors.end(), failures[index].begin(), failures[index].end());
    }
    if (!errors.empty()) {
        throw CompileError(std::move(errors));
    }
    return translated;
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

    std::set<std::string_view> without;
    for (const std::string& feature : options.without) {
        if (!without.insert(feature).second) {
            throw std::invalid_argument(std::format("The feature \"{}\" is left out twice.", feature));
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

std::vector<CompileJob> Compiler::makeJobs(const ShaderSource& source, const std::vector<std::string>& without) {
    if (source.programs.empty()) {
        throw CompileError(Diagnostic{.file = source.files.front(), .message = "The file declares no program. Declare one with \"@program\", such as \"@program sprite sprite_vs sprite_fs\"."});
    }

    // The bits of the features that the options leave out, of which the source may declare only some.
    std::uint64_t leftOut = 0;
    for (std::size_t feature = 0; feature < source.features.size(); ++feature) {
        if (std::ranges::find(without, source.features[feature].name) != without.end()) {
            leftOut |= std::uint64_t{1} << feature;
        }
    }

    std::vector<CompileJob> jobs;
    for (VariantExpander::Variant& variant : VariantExpander::expand(source)) {
        if ((variant.key & leftOut) == 0) {
            const ShaderSource::Program& program = source.programs[variant.program];
            jobs.push_back({.name = std::move(variant.name), .program = &program, .key = variant.key, .shown = variant.shown, .requirements = source.getRequirements(program, variant.key)});
        }
    }
    if (jobs.empty()) {
        throw std::invalid_argument("Every variant of the source takes a feature that \"--without\" leaves out, so the package would hold no program. Leave out fewer features.");
    }
    return jobs;
}

// A variant runs only on the targets that run its kind and have its requirements, so at least one of them compiles once the variant does. Each program reports its first variant that runs on none.
void Compiler::checkTargets(const ShaderSource& source, const std::vector<CompileJob>& jobs, const std::vector<Package::Target>& targets) {
    std::vector<Diagnostic> errors;
    for (const ShaderSource::Program& program : source.programs) {
        const CompileJob* job = nullptr;
        for (const CompileJob& variant : jobs) {
            if (variant.program == &program && std::ranges::none_of(targets, [&variant](Package::Target target) { return variant.runs(target); })) {
                job = &variant;
                break;
            }
        }
        if (job == nullptr) {
            continue;
        }

        std::vector<std::string> reasons;
        for (const Package::Target target : targets) {
            reasons.push_back(std::format("\"{}\" {}", Package::targetName(target), describeLack(*job, target)));
        }
        const std::string subject = job->name == program.name ? std::format("The program \"{}\"", program.name) : std::format("The variant \"{}\" of the program \"{}\"", job->name, program.name);
        errors.push_back(source.diagnose(program.location, std::format("{} runs on none of the targets that compile, since {}. Compile it for another target too.", subject, Names::joined(reasons, "and"))));
    }
    if (!errors.empty()) {
        throw CompileError(std::move(errors));
    }
}

// What a target that does not run the variant lacks, the compute stage or the first requirement of the variant that its language does not have.
std::string_view Compiler::describeLack(const CompileJob& job, Package::Target target) {
    if (job.program->kind == Package::Kind::Compute && !Package::runsCompute(target)) {
        return "has no compute stage";
    }
    if ((job.requirements & Package::requirementBit(Package::Requirement::Subgroups)) != 0 && !Package::hasRequirement(target, Package::Requirement::Subgroups)) {
        return "has no subgroup functions";
    }
    return "has no view index of a pass of two views";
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

// The three kinds of Metal share their codes, which the reader of a package allows them alone. A target with a Metal library keeps its codes apart, since the same Metal code compiles into another library for each target, and every other target keeps its own, even where the code of GLSL ES 3.00 takes the version of GLSL ES 3.10 for what only that version reads.
int Compiler::sourceGroup(Package::Target target, const Options& options) {
    const bool metal = target == Package::Target::MslMacos || target == Package::Target::MslIos || target == Package::Target::MslIosSimulator;
    const bool library = std::ranges::find(options.metalLibraries, target, &MetalLibrary::target) != options.metalLibraries.end();
    return metal && !library ? -1 : static_cast<int>(target);
}

// The bits of the features that the "@variants" tags of the programs of the source name, also of those that the options leave out.
std::uint64_t Compiler::findTaken(const ShaderSource& source) {
    std::uint64_t taken = 0;
    for (const ShaderSource::Variants& variants : source.variants) {
        if (variants.program == "*") {
            continue;
        }
        for (const ShaderSource::Group& group : variants.groups) {
            for (const std::vector<std::size_t>& alternative : group.alternatives) {
                for (const std::size_t feature : alternative) {
                    taken |= std::uint64_t{1} << feature;
                }
            }
        }
    }
    return taken;
}

Package Compiler::assemble(const ShaderSource& source, const std::filesystem::path& input, const std::vector<CompileJob>& jobs, std::vector<Package::Code>& translated, std::deque<PackedCode> codes, const std::vector<Package::Target>& targets) {
    Package package{.name = PathText::of(input.stem())};
    for (const ShaderSource::Feature& feature : source.features) {
        package.features.push_back({.name = feature.name, .defines = feature.defines, .constant = feature.constant});
    }
    for (const ShaderSource::Switch& part : source.switches) {
        package.switches.push_back(part.name);
    }
    package.properties = source.properties;
    package.graphFeatures = source.graphFeatures;

    // Every distinct code of the pool is listed once, in the order the programs and their targets first use it, under the target that first uses it.
    std::vector<int> listed(codes.size(), -1);
    for (std::size_t job = 0; job < jobs.size(); ++job) {
        Package::Program program{.name = jobs[job].name, .program = jobs[job].program->name, .key = jobs[job].key, .shown = jobs[job].shown, .kind = jobs[job].program->kind, .requirements = jobs[job].requirements};
        for (std::size_t target = 0; target < targets.size(); ++target) {
            if (!jobs[job].runs(targets[target])) {
                continue;
            }
            Package::Code& code = translated[job * targets.size() + target];
            for (const Package::Stage stage : Package::stagesOf(program.kind)) {
                Package::Function& function = code.getFunction(stage);
                const auto pooled = static_cast<std::size_t>(function.source);
                if (listed[pooled] < 0) {
                    listed[pooled] = static_cast<int>(package.sources.size());
                    package.sources.push_back({.target = code.target, .code = std::move(codes[pooled])});
                }
                function.source = listed[pooled];
            }
            program.targets.push_back(std::move(code));
        }
        package.programs.push_back(std::move(program));
    }

    // The codes of each target sit together in the order of the targets, so the chunks of a package hold the codes of one target each. Within a target the codes of each stage sit together and follow their size, then the smallest key of the variants that use them, since the variants of a stage with as much code turn on the same parts of it, so each chunk holds codes that repeat each other and compresses far better than codes in the order of the keys.
    std::vector<std::uint64_t> keys(package.sources.size(), ~std::uint64_t{0});
    std::vector<Package::Stage> stages(package.sources.size(), Package::Stage::Vertex);
    for (const Package::Program& program : package.programs) {
        for (const Package::Code& code : program.targets) {
            for (const Package::Stage stage : Package::stagesOf(program.kind)) {
                const auto used = static_cast<std::size_t>(code.getFunction(stage).source);
                keys[used] = std::min(keys[used], program.key);
                stages[used] = stage;
            }
        }
    }
    std::vector<int> order(package.sources.size());
    for (std::size_t index = 0; index < order.size(); ++index) {
        order[index] = static_cast<int>(index);
    }
    // clang-format off
    std::ranges::stable_sort(order, {}, [&package, &keys, &stages](int index) {
        const auto place = static_cast<std::size_t>(index);
        const Package::Source& source = package.sources[place];
        return std::tuple(static_cast<int>(source.target), static_cast<int>(stages[place]), source.code.size() + source.library.size(), keys[place]);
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
            for (const Package::Stage stage : Package::stagesOf(program.kind)) {
                Package::Function& function = code.getFunction(stage);
                function.source = places[static_cast<std::size_t>(function.source)];
            }
        }
    }
    return package;
}

} // namespace haylen::shaderc
