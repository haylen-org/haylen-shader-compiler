#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace haylen::shaderc {

// Runs the tools that a compilation hands files to, such as the Metal toolchain of Xcode and the shader tool of a port, and reads the files they write.
class ToolProcess {
  public:
    // Starts the program that the first argument names, found on the path, with the other arguments as they are and its output and errors in the log, waits for it, and returns whether it exited with the status 0. Threads run their tools at once, and a program that cannot start writes the reason into the log.
    [[nodiscard]] static bool run(const std::vector<std::string>& arguments, const std::filesystem::path& log);

    static void writeFile(const std::filesystem::path& path, std::string_view bytes);
    [[nodiscard]] static std::string readFile(const std::filesystem::path& path);

    // The output of a tool as one line, for a message.
    [[nodiscard]] static std::string readLog(const std::filesystem::path& path);

  private:
    [[nodiscard]] static std::wstring widen(std::string_view text);
    [[nodiscard]] static std::wstring quote(std::string_view argument);
};

} // namespace haylen::shaderc
