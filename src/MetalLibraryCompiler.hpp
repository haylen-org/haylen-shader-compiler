#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "StageCache.hpp"
#include "ThreadPool.hpp"
#include "haylen/shaderc/Compiler.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Compiles the Metal code of a package into Metal libraries with the toolchain of Xcode, which "xcrun" finds, so a device loads a library instead of compiling the code when a program is made.
class MetalLibraryCompiler {
  public:
    // Finds the Metal compiler of each library of the list, whose libraries keep the lines and the code of their source when `sourceMap` asks for them. Throws `std::runtime_error` with the output of the toolchain when it lacks one.
    MetalLibraryCompiler(std::span<const Compiler::MetalLibrary> libraries, bool sourceMap);

    // What the libraries depend on besides the code: the versions of the compilers and of the SDKs, with their options, but not the folders that hold them on this machine.
    [[nodiscard]] std::string getIdentity() const;

    // Gives every source of each target of the list its library. The stage cache keeps the libraries. Throws `std::runtime_error` with the output of the toolchain when it cannot compile one.
    void compile(Package& package, const StageCache& cache, ThreadPool& pool) const;

  private:
    // The Metal compiler of an SDK with the arguments that every library of a target takes, and what the results depend on besides the code.
    struct Tool {
        const Compiler::MetalLibrary* library = nullptr;
        std::vector<std::string> command;
        std::string identity;
    };

    std::vector<Tool> tools;

    [[nodiscard]] static Tool findTool(const Compiler::MetalLibrary& library, bool sourceMap, const std::filesystem::path& log);
    [[nodiscard]] static std::string withoutFolder(std::string_view version);
    [[nodiscard]] static std::string ask(const std::vector<std::string>& command, const Compiler::MetalLibrary& library, const std::filesystem::path& log);
    [[nodiscard]] static StageCache::Bytes describe(const std::string& code, const Tool& tool);
    [[nodiscard]] static StageCache::Bytes build(const std::string& code, const Tool& tool, const std::filesystem::path& folder, std::size_t index);
};

} // namespace haylen::shaderc
