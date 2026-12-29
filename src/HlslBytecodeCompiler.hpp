#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "StageCache.hpp"
#include "ThreadPool.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Compiles the HLSL of a package into the bytecode of shader model 5.0 with the shader compiler that Windows ships, "d3dcompiler_47.dll", so a device of Direct3D loads the bytecode instead of compiling the HLSL when a program is made.
class HlslBytecodeCompiler {
  public:
    // Loads the compiler of the system. Throws `std::runtime_error` on a system without it.
    HlslBytecodeCompiler();

    // What the bytecode depends on besides the HLSL with its entry point and its profile: the build of the compiler and its flags.
    [[nodiscard]] const std::string& getIdentity() const noexcept {
        return identity;
    }

    // Gives every source of the target "hlsl5" its bytecode. The stage cache keeps the bytecode. Throws `std::runtime_error` with the messages of the compiler when it refuses a source.
    void compile(Package& package, const StageCache& cache, ThreadPool& pool) const;

  private:
    // Compiles the HLSL of a stage of the program that the message of a failure names.
    using Build = std::function<StageCache::Bytes(std::string_view code, const Package::Function& stage, std::string_view program)>;

    Build build;
    std::string identity;

    [[nodiscard]] StageCache::Bytes describe(std::string_view code, const Package::Function& stage) const;
    [[nodiscard]] static StageCache::Bytes run(void* function, std::string_view code, const Package::Function& stage, std::string_view program);
};

} // namespace haylen::shaderc
