#include "haylen/shaderc/CommandLine.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <ostream>
#include <stdexcept>

#include "Names.hpp"
#include "PathText.hpp"
#include "SourceDigest.hpp"
#include "haylen/shaderc/CompileError.hpp"
#include "haylen/shaderc/PackageWriter.hpp"

namespace haylen::shaderc {

int CommandLine::run(std::span<const std::string_view> arguments, std::ostream& out, std::ostream& err) {
    if (std::ranges::find(arguments, "--help") != arguments.end()) {
        out << usage();
        return kSuccess;
    }
    if (std::ranges::find(arguments, "--version") != arguments.end()) {
        out << "haylen-shaderc " << HAYLEN_SHADERC_VERSION << "\nDigest of the sources: " << SourceDigest::kValue << '\n';
        return kSuccess;
    }

    const Parsed parsed = parse(arguments);
    if (!parsed.arguments) {
        err << "haylen-shaderc: error: " << parsed.error << "\nRun \"haylen-shaderc --help\" to see how to use it.\n";
        return kBadArguments;
    }

    try {
        const Compiler compiler;
        Compiler::Options options = parsed.arguments->options;
        options.cacheOverflowed = [&options, &err](std::uintmax_t bytes) { err << describeOverflow(options, bytes) << '\n'; };
        const std::vector<std::uint8_t> package = parsed.arguments->hlslBytecode ? compiler.addBytecode({.input = options.input, .cache = options.cache, .cacheSize = options.cacheSize, .cacheOverflowed = options.cacheOverflowed, .fastCompression = options.fastCompression, .threads = options.threads}) : compiler.compilePackage(options);
        PackageWriter::save(package, parsed.arguments->output);
    } catch (const std::invalid_argument& error) {
        err << "haylen-shaderc: error: " << error.what() << "\nRun \"haylen-shaderc --help\" to see how to use it.\n";
        return kBadArguments;
    } catch (const CompileError& error) {
        for (const Diagnostic& diagnostic : error.getDiagnostics()) {
            err << diagnostic.toString() << '\n';
        }
        return kCompileFailed;
    } catch (const std::runtime_error& error) {
        err << "haylen-shaderc: error: " << error.what() << '\n';
        return kCompileFailed;
    }
    return kSuccess;
}

CommandLine::Parsed CommandLine::parse(std::span<const std::string_view> arguments) {
    Arguments result;
    std::optional<std::filesystem::path> input;
    std::optional<std::filesystem::path> output;
    std::optional<std::uintmax_t> cacheSize;
    // The first option that says how a source compiles, which a package that was compiled before does not take.
    std::string_view sourceOption;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const std::string_view argument = arguments[index];
        const bool takesValue = argument == "--output" || argument == "--include" || argument == "--target" || argument == "--metal-library" || argument == "--port-from" || argument == "--port-command" || argument == "--without" || argument == "--cache" || argument == "--cache-size";
        const bool describesSource = argument == "--source-map" || (takesValue && argument != "--output" && !argument.starts_with("--cache"));
        if (describesSource && sourceOption.empty()) {
            sourceOption = argument;
        }
        if (argument == "--hlsl-bytecode") {
            if (result.hlslBytecode) {
                return {.error = "The option \"--hlsl-bytecode\" is given twice."};
            }
            result.hlslBytecode = true;
            continue;
        }
        if (argument == "--source-map") {
            if (result.options.sourceMap) {
                return {.error = "The option \"--source-map\" is given twice."};
            }
            result.options.sourceMap = true;
            continue;
        }
        if (argument == "--fast-compression") {
            if (result.options.fastCompression) {
                return {.error = "The option \"--fast-compression\" is given twice."};
            }
            result.options.fastCompression = true;
            continue;
        }
        if (!takesValue && argument.starts_with('-') && argument.size() > 1) {
            return {.error = std::format("The option \"{}\" does not exist.", argument)};
        }
        if (!takesValue) {
            if (input) {
                return {.error = std::format("The command takes one input file, but it is given \"{}\" and \"{}\".", PathText::of(*input), argument)};
            }
            input = PathText::from(argument);
            continue;
        }

        if (index + 1 == arguments.size() || arguments[index + 1].empty()) {
            return {.error = std::format("The option \"{}\" needs a value after it.", argument)};
        }
        const std::string_view value = arguments[++index];
        if (argument == "--output") {
            if (output) {
                return {.error = "The option \"--output\" is given twice."};
            }
            output = PathText::from(value);
        } else if (argument == "--cache") {
            if (result.options.cache) {
                return {.error = "The option \"--cache\" is given twice."};
            }
            result.options.cache = PathText::from(value);
        } else if (argument == "--cache-size") {
            if (cacheSize) {
                return {.error = "The option \"--cache-size\" is given twice."};
            }
            cacheSize = parseCacheSize(value);
            if (!cacheSize) {
                return {.error = std::format("The cache size \"{}\" is no whole number of GiB from 1 to {}.", value, kMaxCacheGibibytes)};
            }
            result.options.cacheSize = *cacheSize;
        } else if (argument == "--include") {
            result.options.includes.push_back(PathText::from(value));
        } else if (argument == "--without") {
            result.options.without.emplace_back(value);
        } else if (argument == "--port-from" || argument == "--port-command") {
            if (!result.options.port) {
                result.options.port = Compiler::PortTool{};
            }
            if (argument == "--port-command") {
                result.options.port->command.emplace_back(value);
                continue;
            }
            const std::optional<Package::Target> target = Package::targetFromName(value);
            if (!target) {
                return {.error = std::format("The target \"{}\" does not exist. The targets are {}.", value, targetList())};
            }
            result.options.port->from = *target;
        } else if (argument == "--metal-library") {
            Compiler::MetalLibrary library;
            if (std::optional<std::string> error = parseMetalLibrary(value, library)) {
                return {.error = std::move(*error)};
            }
            result.options.metalLibraries.push_back(std::move(library));
        } else {
            const std::optional<Package::Target> target = Package::targetFromName(value);
            if (!target) {
                return {.error = std::format("The target \"{}\" does not exist. The targets are {}.", value, targetList())};
            }
            result.options.targets.push_back(*target);
        }
    }

    if (!input) {
        return {.error = "The command needs an input file, such as \"haylen-shaderc sprite.glsl --output sprite.shader\"."};
    }
    if (!output) {
        return {.error = "The command needs the package to write, which \"--output\" names."};
    }
    if (cacheSize && !result.options.cache) {
        return {.error = "The option \"--cache-size\" needs the folder that \"--cache\" names."};
    }
    if (result.hlslBytecode && !sourceOption.empty()) {
        return {.error = std::format("The option \"--hlsl-bytecode\" takes a package that was compiled before, so give \"{}\" to the command that compiles its source.", sourceOption)};
    }
    result.options.input = *input;
    result.output = *output;
    return {.arguments = std::move(result)};
}

std::optional<std::uintmax_t> CommandLine::parseCacheSize(std::string_view value) {
    std::uintmax_t gibibytes = 0;
    const auto [end, failure] = std::from_chars(value.data(), value.data() + value.size(), gibibytes);
    if (failure != std::errc{} || end != value.data() + value.size() || gibibytes == 0 || gibibytes > kMaxCacheGibibytes) {
        return std::nullopt;
    }
    return gibibytes << 30U;
}

// The size rounds up, so it never reads as the size that the folder keeps.
std::string CommandLine::describeOverflow(const Compiler::Options& options, std::uintmax_t bytes) {
    const std::uintmax_t gibibyte = std::uintmax_t{1} << 30U;
    const std::uintmax_t size = bytes / gibibyte + (bytes % gibibyte == 0 ? 0 : 1);
    return std::format("haylen-shaderc: The cache folder \"{}\" takes {} GiB, more than its {} GiB, because the compilations of the last day used all of it. Give it more room with \"--cache-size\".", PathText::of(*options.cache), size, options.cacheSize / gibibyte);
}

std::optional<std::string> CommandLine::parseMetalLibrary(std::string_view value, Compiler::MetalLibrary& library) {
    // A Metal library reads "target=sdk,triple".
    const std::size_t equals = value.find('=');
    const std::size_t comma = value.find(',', equals == std::string_view::npos ? 0 : equals);
    if (equals == std::string_view::npos || comma == std::string_view::npos || comma == equals + 1 || comma + 1 == value.size()) {
        return std::format("The Metal library \"{}\" names no target, SDK and triple. Write it as \"--metal-library msl-macos=macosx,air64-apple-macos12.0\".", value);
    }
    const std::optional<Package::Target> target = Package::targetFromName(value.substr(0, equals));
    if (!target) {
        return std::format("The target \"{}\" does not exist. The targets are {}.", value.substr(0, equals), targetList());
    }
    library.target = *target;
    library.sdk = std::string(value.substr(equals + 1, comma - equals - 1));
    library.triple = std::string(value.substr(comma + 1));
    return std::nullopt;
}

std::string CommandLine::targetList() {
    std::vector<std::string_view> names;
    for (const Package::Target target : Package::kTargets) {
        names.push_back(Package::targetName(target));
    }
    return Names::quoted(names, "and");
}

std::string CommandLine::usage() {
    return std::format(R"(Usage: haylen-shaderc <input.glsl> --output <file.shader> [options]
       haylen-shaderc <input.shader> --output <file.shader> --hlsl-bytecode [--cache <folder>] [--cache-size <GiB>] [--fast-compression]

Compiles a source of the Haylen shader language into a Haylen shader package, with every variant that its "@variants" tags declare, or adds the bytecode of its HLSL to a package.

Options:
  --output <file>               The package to write.
  --include <folder>            A folder where "@include" looks for files after the folder of the file that includes them. Repeat it for more folders, which it searches in order.
  --target <name>               Compiles for this target. Repeat it for more targets. Without it, every target compiles.
  --cache <folder>              A folder that keeps each stage as it compiles, so the next compilations compile only the stages that a change reaches. Any number of compilations share it at once, and it lets go of the stages that no compilation used for the longest time.
  --cache-size <GiB>            The size in GiB that the folder of "--cache" keeps, 5 without it. What was used within the last day stays in any case.
  --fast-compression            Writes the package in less time and about a sixth larger, for a build of every day that does not ship.
  --hlsl-bytecode               Reads a package that was compiled before instead of a source and stores the bytecode of every source of the target "hlsl5" next to it, which the shader compiler of Windows makes, so Direct3D 11 compiles no HLSL. It runs only on Windows.
  --metal-library <target>=<sdk>,<triple>
                                Compiles every source of a Metal target into a Metal library with the toolchain of Xcode, for the SDK and the target triple given, such as "msl-macos=macosx,air64-apple-macos12.0". Repeat it for more targets.
  --port-command <argument>     An argument of the shader tool of a port, which runs once for every stage of the target that "--port-from" names, with the file of its code and the file to write after the arguments, and writes the target "port". Repeat it for every argument.
  --port-from <target>          The target whose code the shader tool of the port reads, "spirv" when it is not given.
  --source-map                  Writes the file and the line of the source of every statement into the code of the SPIR-V, Metal and HLSL targets and the source with its lines into the Metal libraries, so the captures of GPU tools show the source.
  --without <feature>           Leaves out every variant that takes the feature, such as a feature that an app never draws with. A feature that the source does not declare leaves out nothing. Repeat it for more features.
  --help                        Shows this help.
  --version                     Shows the version and the digest of the sources that this compiler was built from. Compilers of one digest share the entries of "--cache".

Targets: {}.

Exit status: 0 when the package is written, 1 when the source does not compile or the package cannot be written, and 2 when the arguments are wrong.
)",
                       targetList());
}

} // namespace haylen::shaderc
