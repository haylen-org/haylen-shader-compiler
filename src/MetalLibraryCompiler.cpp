#include "MetalLibraryCompiler.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>

#include "PathText.hpp"
#include "ToolProcess.hpp"
#include "WorkFolder.hpp"

namespace haylen::shaderc {

void MetalLibraryCompiler::compile(Package& package, std::span<const Compiler::MetalLibrary> libraries, ThreadPool& pool) {
    if (libraries.empty()) {
        return;
    }

    const WorkFolder folder;
    std::vector<std::size_t> sources;
    for (std::size_t index = 0; index < package.sources.size(); ++index) {
        if (std::ranges::find(libraries, package.sources[index].target, &Compiler::MetalLibrary::target) != libraries.end()) {
            sources.push_back(index);
        }
    }

    // clang-format off
    pool.run(sources.size(), [&](std::size_t place) {
        Package::Source& source = package.sources[sources[place]];
        const Compiler::MetalLibrary& library = *std::ranges::find(libraries, source.target, &Compiler::MetalLibrary::target);
        source.library = build(source.code, library, folder.getPath(), sources[place]);
    });
    // clang-format on
}

std::vector<std::uint8_t> MetalLibraryCompiler::build(const std::string& code, const Compiler::MetalLibrary& library, const std::filesystem::path& folder, std::size_t index) {
    const std::filesystem::path input = folder / std::format("{}.metal", index);
    const std::filesystem::path output = folder / std::format("{}.metallib", index);
    const std::filesystem::path log = folder / std::format("{}.log", index);
    ToolProcess::writeFile(input, code);

    if (!ToolProcess::run({"xcrun", "-sdk", library.sdk, "metal", "-target", library.triple, PathText::of(input), "-o", PathText::of(output)}, log)) {
        throw std::runtime_error(std::format("The Metal toolchain of Xcode cannot compile a library of the target \"{}\" with the SDK \"{}\" for \"{}\", and it reports \"{}\". Install it with \"xcodebuild -downloadComponent MetalToolchain\".", Package::targetName(library.target), library.sdk, library.triple, ToolProcess::readLog(log)));
    }

    const std::string bytes = ToolProcess::readFile(output);
    if (bytes.empty()) {
        throw std::runtime_error(std::format("The Metal toolchain of Xcode wrote no library at \"{}\".", PathText::of(output)));
    }
    return {bytes.begin(), bytes.end()};
}

} // namespace haylen::shaderc
