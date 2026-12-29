#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "haylen/shaderc/Diagnostic.hpp"
#include "haylen/shaderc/Package.hpp"
#include "haylen/shaderc/PackedCode.hpp"

namespace haylen::shaderc {

class MetalLibraryCompiler;
class SourcePool;
class StageCache;
class ThreadPool;
struct CompileJob;
struct ShaderSource;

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

    // The bytes that the folder of a cache keeps besides what was used within the last day, which holds the shaders of an app many times over.
    static constexpr std::uintmax_t kCacheSize = std::uintmax_t{5} << 30U;

    // Without targets every target compiles. The features of `without` leave out every variant that takes one of them, and a feature that the source does not declare leaves out nothing. A source map gives the code of the targets that name lines the file and the line of the source of each instruction, so the captures of the GPU tools show the source. The fast compression writes the package at `PackageWriter::kFastLevel`. A cache names the folder where the compilation keeps each stage that it compiles and finds the stages that it does not have to compile again, which gives the same package and may be shared by any number of compilations at once, and the compilation removes what no compilation used for more than a day from that folder while it holds more than the bytes of `cacheSize`. The function `cacheOverflowed` receives the bytes that the folder holds when what was used within the last day alone takes more. Zero threads start one thread per processor.
    struct Options {
        std::filesystem::path input;
        std::vector<std::filesystem::path> includes;
        std::vector<Package::Target> targets;
        std::vector<std::string> without;
        std::vector<MetalLibrary> metalLibraries;
        std::optional<PortTool> port;
        std::optional<std::filesystem::path> cache;
        std::uintmax_t cacheSize = kCacheSize;
        std::function<void(std::uintmax_t)> cacheOverflowed;
        bool sourceMap = false;
        bool fastCompression = false;
        unsigned threads = 0;
    };

    // The package that `addBytecode` reads, with the cache, the compression and the threads that `Options` describes.
    struct BytecodeOptions {
        std::filesystem::path input;
        std::optional<std::filesystem::path> cache;
        std::uintmax_t cacheSize = kCacheSize;
        std::function<void(std::uintmax_t)> cacheOverflowed;
        bool fastCompression = false;
        unsigned threads = 0;
    };

    Compiler();
    ~Compiler();
    Compiler(const Compiler&) = delete;
    Compiler& operator=(const Compiler&) = delete;

    // Throws `std::invalid_argument` for options that name a target or a feature of `without` twice, leave out every variant of the source, name the target "port", a Metal library of a target that is no Metal target or does not compile, or a shader tool of a port that reads a target that does not compile, `CompileError` with every error of the source, and `std::runtime_error` when the toolchain of Xcode or the shader tool of a port fails or the cache cannot be written.
    [[nodiscard]] Package compile(const Options& options) const;

    // Returns the bytes that `PackageWriter` writes for the package of `compile`, which the cache keeps whole, so a compilation of the same files with the same options takes them from it. Throws what both throw.
    [[nodiscard]] std::vector<std::uint8_t> compilePackage(const Options& options) const;

    // Returns the bytes of a package that was compiled before, whose every source of HLSL for shader model 5.0 gets the bytecode that the shader compiler of Windows makes from it, next to the HLSL. The cache keeps each bytecode and the whole package. Throws `std::runtime_error` on a system without that compiler, for a file that is no package of this version of the format, when the compiler refuses a source and when the cache cannot be written.
    [[nodiscard]] std::vector<std::uint8_t> addBytecode(const BytecodeOptions& options) const;

  private:
    static void trim(const StageCache& cache, std::uintmax_t size, const std::function<void(std::uintmax_t)>& overflowed);
    [[nodiscard]] static Package build(const Options& options, const ShaderSource& source, const MetalLibraryCompiler& metal, const StageCache& cache);
    [[nodiscard]] static std::vector<std::uint8_t> describe(const Options& options, const ShaderSource& source, std::string_view metal);
    static void checkOptions(const Options& options);
    [[nodiscard]] static std::vector<CompileJob> makeJobs(const ShaderSource& source, const std::vector<std::string>& without);
    [[nodiscard]] static std::vector<Package::Target> chooseTargets(const Options& options);
    static void checkTargets(const ShaderSource& source, const std::vector<CompileJob>& jobs, const std::vector<Package::Target>& targets);
    [[nodiscard]] static std::string_view describeLack(const CompileJob& job, Package::Target target);
    [[nodiscard]] static std::vector<Package::Code> translate(const Options& options, const ShaderSource& source, const std::vector<CompileJob>& jobs, const std::vector<Package::Target>& targets, SourcePool& sources, const StageCache& cache, ThreadPool& pool);
    [[nodiscard]] static std::uint64_t findTaken(const ShaderSource& source);
    [[nodiscard]] static int sourceGroup(Package::Target target, const Options& options);
    [[nodiscard]] static Package assemble(const ShaderSource& source, const std::filesystem::path& input, const std::vector<CompileJob>& jobs, std::vector<Package::Code>& translated, std::deque<PackedCode> codes, const std::vector<Package::Target>& targets);
};

} // namespace haylen::shaderc
