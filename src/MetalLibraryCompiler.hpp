#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "ThreadPool.hpp"
#include "haylen/shaderc/Compiler.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Compiles the Metal code of a package into Metal libraries with the toolchain of Xcode, which "xcrun" runs, so a device loads a library instead of compiling the code when a program is made.
class MetalLibraryCompiler {
  public:
    // Gives every source of each target of the list its library. Throws `std::runtime_error` with the output of the toolchain when it cannot compile one.
    static void compile(Package& package, std::span<const Compiler::MetalLibrary> libraries, ThreadPool& pool);

  private:
    [[nodiscard]] static std::vector<std::uint8_t> build(const std::string& code, const Compiler::MetalLibrary& library, const std::filesystem::path& folder, std::size_t index);
};

} // namespace haylen::shaderc
