#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "ShaderSource.hpp"
#include "StageCache.hpp"
#include "ThreadPool.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Compiles the HLSL of shader model 6.1 of the target "dxil" into DXIL with the library of DXC, which validates and signs every container, so Direct3D 12 loads the code as it is. A warning of DXC is an error, so the code that the compiler writes compiles clean.
class DxilCompiler {
  public:
    // Replaces every source of the target "dxil" with the DXIL container of its entry point, once for each distinct source, since the variants of a program share most of their stages. With `sourceMap` a container keeps the debug information of its code, which the GPU tools of Direct3D 12 show, and otherwise neither the debug information nor the reflection. The stage cache keeps the containers. Throws `CompileError` with the messages of DXC for a source it cannot compile.
    static void compile(Package& package, const ShaderSource& source, bool sourceMap, const StageCache& cache, ThreadPool& pool);

  private:
    // The first function of a program that runs a source, which names its entry point and profile and the stage of the source that an error points at.
    struct User {
        const Package::Function* function = nullptr;
        const ShaderSource::Stage* stage = nullptr;
    };

    struct Release {
        template <typename T> void operator()(T* object) const noexcept {
            object->Release();
        }
    };

    template <typename T> using Owned = std::unique_ptr<T, Release>;

    [[nodiscard]] static StageCache::Bytes describe(const std::string& code, const Package::Function& function, bool sourceMap);
    [[nodiscard]] static StageCache::Bytes build(const std::string& code, std::string_view entry, std::string_view profile, bool sourceMap);
    [[nodiscard]] static std::wstring widen(std::string_view text);
};

} // namespace haylen::shaderc
