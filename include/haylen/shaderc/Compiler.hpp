#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "haylen/shaderc/Diagnostic.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

struct ShaderSource;
struct Translation;

// Compiles a source of the Haylen shader language into a package with the code of every target, as `docs/language.md` describes.
class Compiler {
  public:
    // The Metal library that the toolchain of Xcode compiles from every source of a Metal target: the SDK that "xcrun" runs the compiler of, such as "macosx", and the target triple of the library, such as "air64-apple-macos12.0".
    struct MetalLibrary {
        Package::Target target = Package::Target::MslMacos;
        std::string sdk;
        std::string triple;
    };

    // The shader tool of a port of Haylen, which writes the code of the device of the port from the code of a target the compiler translates. The compiler runs the command once for every distinct code of that target, with the file of the code and the file to write after its arguments.
    struct PortTool {
        Package::Target from = Package::Target::Spirv;
        std::vector<std::string> command;
    };

    // Without targets every target compiles. Zero threads start one thread per processor.
    struct Options {
        std::filesystem::path input;
        std::vector<std::filesystem::path> includes;
        std::vector<Package::Target> targets;
        std::vector<MetalLibrary> metalLibraries;
        std::optional<PortTool> port;
        unsigned threads = 0;
    };

    Compiler();
    ~Compiler();
    Compiler(const Compiler&) = delete;
    Compiler& operator=(const Compiler&) = delete;

    // Throws `std::invalid_argument` for options that name a target twice, the target "port", a Metal library of a target that is no Metal target or does not compile, or a shader tool of a port that reads a target that does not compile, `CompileError` with every error of the source, and `std::runtime_error` when the toolchain of Xcode or the shader tool of a port fails.
    [[nodiscard]] Package compile(const Options& options) const;

  private:
    // The characters of the words of the code, which names and keywords are made of.
    static constexpr std::string_view kWordCharacters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";

    struct Job;
    struct Level;
    struct Built;

    static void checkOptions(const Options& options);
    [[nodiscard]] static std::vector<Job> makeJobs(const ShaderSource& source);
    [[nodiscard]] static std::vector<Package::Target> chooseTargets(const Options& options);
    [[nodiscard]] static std::vector<bool> findStorageStages(const ShaderSource& source);
    static void build(Built& built, const Job& job, const ShaderSource& source, const std::vector<Package::Target>& targets, const std::vector<bool>& storageStages);
    static void checkPortable(const Level& level, const Job& job, const ShaderSource& source, std::vector<Diagnostic>& errors);
    static void checkTags(const ShaderSource& source, const std::vector<Job>& jobs, const std::vector<Built>& built, std::vector<Diagnostic>& errors);
    [[nodiscard]] static bool declaresInCode(const ShaderSource& source, std::size_t stage, std::string_view name);
    [[nodiscard]] static std::string withoutComments(std::string_view text, bool& inComment);
    [[nodiscard]] static bool hasWord(std::string_view text, std::string_view word);
    [[nodiscard]] static Translation translate(const Level& level, const Job& job, const ShaderSource& source, Package::Target target);
    [[nodiscard]] static Package assemble(const ShaderSource& source, const std::filesystem::path& input, const std::vector<Job>& jobs, std::vector<Translation>& translations, std::size_t targets, const Options& options);
};

} // namespace haylen::shaderc
