#include "MetalLibraryCompiler.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "ByteWriter.hpp"
#include "PathText.hpp"
#include "ToolProcess.hpp"
#include "WorkFolder.hpp"

namespace haylen::shaderc {

MetalLibraryCompiler::MetalLibraryCompiler(std::span<const Compiler::MetalLibrary> libraries, bool sourceMap) {
    if (libraries.empty()) {
        return;
    }
    const WorkFolder folder;
    for (const Compiler::MetalLibrary& library : libraries) {
        tools.push_back(findTool(library, sourceMap, folder.getPath() / std::format("tool-{}.log", tools.size())));
    }
}

std::string MetalLibraryCompiler::getIdentity() const {
    std::string identity;
    for (const Tool& tool : tools) {
        identity += std::format("{}\n{}\n", Package::targetName(tool.library->target), tool.identity);
    }
    return identity;
}

void MetalLibraryCompiler::compile(Package& package, const StageCache& cache, ThreadPool& pool) const {
    if (tools.empty()) {
        return;
    }

    const WorkFolder folder;
    const auto targetOf = [](const Tool& tool) { return tool.library->target; };
    std::vector<std::size_t> sources;
    for (std::size_t index = 0; index < package.sources.size(); ++index) {
        if (std::ranges::find(tools, package.sources[index].target, targetOf) != tools.end()) {
            sources.push_back(index);
        }
    }

    // clang-format off
    pool.run(sources.size(), [&](std::size_t place) {
        Package::Source& source = package.sources[sources[place]];
        const Tool& tool = *std::ranges::find(tools, source.target, targetOf);
        const std::string code = source.code.read();
        const auto make = [&code, &tool, &folder, &sources, place] { return build(code, tool, folder.getPath(), sources[place]); };
        source.library = cache.take(StageCache::Step::MetalLibrary, describe(code, tool), make);
    });
    // clang-format on
}

// The compiler and the SDK are found once for all the sources, since "xcrun" takes longer to find them than a short stage takes to compile.
MetalLibraryCompiler::Tool MetalLibraryCompiler::findTool(const Compiler::MetalLibrary& library, bool sourceMap, const std::filesystem::path& log) {
    const std::string compiler = ask({"xcrun", "-sdk", library.sdk, "-f", "metal"}, library, log);
    const std::string sdk = ask({"xcrun", "-sdk", library.sdk, "--show-sdk-path"}, library, log);
    const std::string build = ask({"xcrun", "-sdk", library.sdk, "--show-sdk-build-version"}, library, log);
    std::vector<std::string> options{"-target", library.triple, "-Werror"};

    // A library of a source map keeps the lines of its code and the code itself, which the frame captures of Metal show.
    if (sourceMap) {
        options.insert(options.end(), {"-gline-tables-only", "-frecord-sources"});
    }
    // The version takes several lines, which a message would join into one.
    static_cast<void>(ask({compiler, "--version"}, library, log));
    Tool tool{.library = &library, .command = {compiler, "-isysroot", sdk}, .identity = withoutFolder(ToolProcess::readFile(log))};
    tool.command.insert(tool.command.end(), options.begin(), options.end());
    options.insert(options.begin(), {library.sdk, build});
    for (const std::string& part : options) {
        tool.identity += '\n' + part;
    }
    return tool;
}

// Xcode mounts its Metal toolchain in a folder with a random name, so the folder tells nothing of the compiler and two machines with the same Xcode share their libraries only without it.
std::string MetalLibraryCompiler::withoutFolder(std::string_view version) {
    static constexpr std::string_view kFolder = "InstalledDir:";
    std::string kept;
    while (!version.empty()) {
        const std::size_t end = std::min(version.find('\n'), version.size());
        const std::string_view line = version.substr(0, end);
        if (!line.starts_with(kFolder)) {
            kept += line;
            kept += '\n';
        }
        version.remove_prefix(std::min(end + 1, version.size()));
    }
    return kept;
}

std::string MetalLibraryCompiler::ask(const std::vector<std::string>& command, const Compiler::MetalLibrary& library, const std::filesystem::path& log) {
    if (!ToolProcess::run(command, log)) {
        throw std::runtime_error(std::format("Xcode has no Metal toolchain or no SDK \"{}\" for the Metal libraries of the target \"{}\", and it reports \"{}\". Install the Metal toolchain with \"xcodebuild -downloadComponent MetalToolchain\" and the SDK with Xcode.", library.sdk, Package::targetName(library.target), ToolProcess::readLog(log)));
    }
    return ToolProcess::readLog(log);
}

StageCache::Bytes MetalLibraryCompiler::describe(const std::string& code, const Tool& tool) {
    ByteWriter inputs;
    inputs.writeString(tool.identity);
    inputs.writeBytes({reinterpret_cast<const std::uint8_t*>(code.data()), code.size()});
    return std::move(inputs.getBytes());
}

StageCache::Bytes MetalLibraryCompiler::build(const std::string& code, const Tool& tool, const std::filesystem::path& folder, std::size_t index) {
    const std::filesystem::path input = folder / std::format("{}.metal", index);
    const std::filesystem::path output = folder / std::format("{}.metallib", index);
    const std::filesystem::path log = folder / std::format("{}.log", index);
    ToolProcess::writeFile(input, code);
    std::vector<std::string> command = tool.command;
    command.insert(command.end(), {PathText::of(input), "-o", PathText::of(output)});
    if (!ToolProcess::run(command, log)) {
        const Compiler::MetalLibrary& library = *tool.library;
        throw std::runtime_error(std::format("The Metal code of the target \"{}\" does not compile into a library with the SDK \"{}\" for \"{}\". The Metal toolchain of Xcode reports \"{}\".", Package::targetName(library.target), library.sdk, library.triple, ToolProcess::readLog(log)));
    }

    const std::string bytes = ToolProcess::readFile(output);
    if (bytes.empty()) {
        throw std::runtime_error(std::format("The Metal toolchain of Xcode wrote no library at \"{}\".", PathText::of(output)));
    }
    return {bytes.begin(), bytes.end()};
}

} // namespace haylen::shaderc
