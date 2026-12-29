#pragma once

#include <cstdint>
#include <iosfwd>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "haylen/shaderc/Compiler.hpp"

namespace haylen::shaderc {

// The command "haylen-shaderc", which compiles one source into one package.
class CommandLine {
  public:
    static constexpr int kSuccess = 0;
    static constexpr int kCompileFailed = 1;
    static constexpr int kBadArguments = 2;

    // Runs the command with the arguments that follow the name of the program and returns its exit status.
    static int run(std::span<const std::string_view> arguments, std::ostream& out, std::ostream& err);

  private:
    struct Arguments {
        Compiler::Options options;
        // Adds the bytecode of the HLSL to the input, a package that was compiled before, instead of compiling a source.
        bool hlslBytecode = false;
        std::filesystem::path output;
    };

    // The arguments, or the sentence that says what is wrong with them.
    struct Parsed {
        std::optional<Arguments> arguments;
        std::string error;
    };

    static constexpr std::uintmax_t kMaxCacheGibibytes = 1024;

    [[nodiscard]] static Parsed parse(std::span<const std::string_view> arguments);
    [[nodiscard]] static std::optional<std::uintmax_t> parseCacheSize(std::string_view value);
    [[nodiscard]] static std::string describeOverflow(const Compiler::Options& options, std::uintmax_t bytes);
    [[nodiscard]] static std::optional<std::string> parseMetalLibrary(std::string_view value, Compiler::MetalLibrary& library);
    [[nodiscard]] static std::string targetList();
    [[nodiscard]] static std::string usage();
};

} // namespace haylen::shaderc
