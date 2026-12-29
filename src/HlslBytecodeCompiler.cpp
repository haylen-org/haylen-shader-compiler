#include "HlslBytecodeCompiler.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>

#include <d3dcompiler.h>
#include <wrl/client.h>
#endif

#include "ByteWriter.hpp"

namespace haylen::shaderc {

#ifdef _WIN32

HlslBytecodeCompiler::HlslBytecodeCompiler() {
    const HMODULE library = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (library == nullptr) {
        throw std::runtime_error("The shader compiler of Direct3D, \"d3dcompiler_47.dll\", is missing from the system folder of Windows.");
    }

    // The library stays loaded until the process ends.
    auto* const function = reinterpret_cast<void*>(GetProcAddress(library, "D3DCompile"));
    if (function == nullptr) {
        throw std::runtime_error("The shader compiler of Direct3D, \"d3dcompiler_47.dll\", lacks the function \"D3DCompile\".");
    }

    // The time stamp and the size in the header of a library name its build, as the symbol servers of Windows look it up.
    const auto* image = reinterpret_cast<const std::byte*>(library);
    const auto* start = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    const auto* header = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + start->e_lfanew);
    identity = std::format("d3dcompiler_47 {:08X} {:X} optimized", header->FileHeader.TimeDateStamp, header->OptionalHeader.SizeOfImage);
    build = [function](std::string_view code, const Package::Function& stage, std::string_view program) { return run(function, code, stage, program); };
}

StageCache::Bytes HlslBytecodeCompiler::run(void* function, std::string_view code, const Package::Function& stage, std::string_view program) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3DBlob> bytecode;
    ComPtr<ID3DBlob> messages;
    const auto compileCode = reinterpret_cast<pD3DCompile>(function);
    const HRESULT status = compileCode(code.data(), code.size(), nullptr, nullptr, nullptr, stage.entry.c_str(), stage.profile.c_str(), D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, bytecode.GetAddressOf(), messages.GetAddressOf());
    if (FAILED(status)) {
        const std::string reason = messages != nullptr ? std::string(static_cast<const char*>(messages->GetBufferPointer()), messages->GetBufferSize()) : std::format("the error 0x{:08X}", static_cast<unsigned long>(status));
        throw std::runtime_error(std::format("The HLSL of the program \"{}\" does not compile with the profile \"{}\". The shader compiler of Direct3D reports \"{}\".", program, stage.profile, reason));
    }

    const auto* bytes = static_cast<const std::uint8_t*>(bytecode->GetBufferPointer());
    return {bytes, bytes + bytecode->GetBufferSize()};
}

#else

HlslBytecodeCompiler::HlslBytecodeCompiler() {
    throw std::runtime_error("The bytecode of HLSL compiles only on Windows, whose system holds the shader compiler of Direct3D.");
}

#endif

void HlslBytecodeCompiler::compile(Package& package, const StageCache& cache, ThreadPool& pool) const {
    // Every program that shares a source gives it the same entry point and profile, so the first one names them.
    struct Use {
        const Package::Function* stage = nullptr;
        const Package::Program* program = nullptr;
    };
    std::vector<Use> uses(package.sources.size());
    for (const Package::Program& program : package.programs) {
        const auto code = std::ranges::find(program.targets, Package::Target::Hlsl5, &Package::Code::target);
        if (code == program.targets.end()) {
            continue;
        }
        for (const Package::Stage kind : Package::stagesOf(program.kind)) {
            const Package::Function& stage = code->getFunction(kind);
            Use& use = uses.at(static_cast<std::size_t>(stage.source));
            if (use.stage == nullptr) {
                use = {.stage = &stage, .program = &program};
            }
        }
    }

    std::vector<std::size_t> sources;
    for (std::size_t index = 0; index < uses.size(); ++index) {
        if (uses[index].stage != nullptr) {
            sources.push_back(index);
        }
    }
    // clang-format off
    pool.run(sources.size(), [&](std::size_t place) {
        Package::Source& source = package.sources[sources[place]];
        const Use& use = uses[sources[place]];
        const std::string code = source.code.read();
        const auto make = [this, &code, &use] { return build(code, *use.stage, use.program->name); };
        source.library = cache.take(StageCache::Step::HlslBytecode, describe(code, *use.stage), make);
    });
    // clang-format on
}

StageCache::Bytes HlslBytecodeCompiler::describe(std::string_view code, const Package::Function& stage) const {
    ByteWriter inputs;
    inputs.writeString(identity);
    inputs.writeString(stage.entry);
    inputs.writeString(stage.profile);
    inputs.writeBytes({reinterpret_cast<const std::uint8_t*>(code.data()), code.size()});
    return std::move(inputs.getBytes());
}

} // namespace haylen::shaderc
