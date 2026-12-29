#include "PortTranslator.hpp"

#include <algorithm>
#include <format>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "PathText.hpp"
#include "ToolProcess.hpp"
#include "WorkFolder.hpp"

namespace haylen::shaderc {

void PortTranslator::translate(Package& package, const Compiler::PortTool& tool, ThreadPool& pool) {
    // Every distinct code of the target that the tool reads becomes one code of the port, at the end of the sources, in the order of the sources it comes from.
    std::map<int, int> ported;
    for (std::size_t index = 0; index < package.sources.size(); ++index) {
        if (package.sources[index].target == tool.from) {
            ported.emplace(static_cast<int>(index), static_cast<int>(package.sources.size() + ported.size()));
        }
    }

    std::vector<std::pair<int, int>> jobs(ported.begin(), ported.end());
    std::vector<Package::Source> written(jobs.size(), Package::Source{.target = Package::Target::Port});
    const WorkFolder folder;
    // clang-format off
    pool.run(jobs.size(), [&](std::size_t place) {
        const std::filesystem::path input = folder.getPath() / std::format("{}.in", place);
        const std::filesystem::path output = folder.getPath() / std::format("{}.out", place);
        const std::filesystem::path log = folder.getPath() / std::format("{}.log", place);
        ToolProcess::writeFile(input, package.sources[static_cast<std::size_t>(jobs[place].first)].code.read());
        std::vector<std::string> arguments = tool.command;
        arguments.push_back(PathText::of(input));
        arguments.push_back(PathText::of(output));
        if (!ToolProcess::run(arguments, log)) {
            throw std::runtime_error(std::format("The shader tool of the port fails on a stage of the target \"{}\", and it reports \"{}\".", Package::targetName(tool.from), ToolProcess::readLog(log)));
        }
        written[place].code = PackedCode(ToolProcess::readFile(output));
        if (written[place].code.size() == 0) {
            throw std::runtime_error("The shader tool of the port wrote no code for a stage.");
        }
    });
    // clang-format on
    for (Package::Source& source : written) {
        package.sources.push_back(std::move(source));
    }

    // A compute program without the code of the target that the tool reads, which has no compute stage, gets no code of the port either.
    for (Package::Program& program : package.programs) {
        const auto from = std::ranges::find(program.targets, tool.from, &Package::Code::target);
        if (from == program.targets.end()) {
            continue;
        }
        Package::Code code = *from;
        code.target = Package::Target::Port;
        for (const Package::Stage stage : Package::stagesOf(program.kind)) {
            Package::Function& function = code.getFunction(stage);
            function.source = ported.at(function.source);
        }
        program.targets.push_back(std::move(code));
    }
}

} // namespace haylen::shaderc
