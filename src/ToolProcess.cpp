#include "ToolProcess.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "PathText.hpp"

namespace haylen::shaderc {

bool ToolProcess::run(const std::vector<std::string>& arguments, const std::filesystem::path& log) {
    std::string command;
    for (const std::string& argument : arguments) {
        command += quote(argument) + " ";
    }
    command += std::format("> {} 2>&1", quote(PathText::of(log)));
#ifdef _WIN32
    // The shell of Windows takes the outer quotes of a command that starts with a quoted program as its own.
    command = "\"" + command + "\"";
#endif
    return std::system(command.c_str()) == 0;
}

void ToolProcess::writeFile(const std::filesystem::path& path, std::string_view bytes) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!stream) {
        throw std::runtime_error(std::format("The file \"{}\" cannot be written for a tool.", PathText::of(path)));
    }
}

std::string ToolProcess::readFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

std::string ToolProcess::readLog(const std::filesystem::path& path) {
    std::string text = readFile(path);
    std::ranges::replace(text, '\n', ' ');
    std::ranges::replace(text, '\r', ' ');
    while (!text.empty() && text.back() == ' ') {
        text.pop_back();
    }
    return text;
}

std::string ToolProcess::quote(std::string_view argument) {
#ifdef _WIN32
    return std::format("\"{}\"", argument);
#else
    std::string quoted = "'";
    for (const char character : argument) {
        quoted += character == '\'' ? std::string("'\\''") : std::string(1, character);
    }
    return quoted + "'";
#endif
}

} // namespace haylen::shaderc
