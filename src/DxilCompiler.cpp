#include "DxilCompiler.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>
#include <vector>

// The interface of DXC builds on the COM types of Windows, which other systems take from the adapter that DXC ships.
#ifdef _WIN32
#include <windows.h>

#include <objidl.h>
#endif

#include <dxc/dxcapi.h>

#include "ByteWriter.hpp"
#include "Translation.hpp"
#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

void DxilCompiler::compile(Package& package, const ShaderSource& source, bool sourceMap, const StageCache& cache, ThreadPool& pool) {
    std::vector<User> users(package.sources.size());
    for (const Package::Program& program : package.programs) {
        const auto code = std::ranges::find(program.targets, Package::Target::Dxil, &Package::Code::target);
        if (code == program.targets.end()) {
            continue;
        }
        const ShaderSource::Program& written = *std::ranges::find(source.programs, program.program, &ShaderSource::Program::name);
        for (const Package::Stage stage : Package::stagesOf(program.kind)) {
            const Package::Function& function = code->getFunction(stage);
            const std::size_t place = stage == Package::Stage::Vertex ? written.vertex : stage == Package::Stage::Fragment ? written.fragment : written.compute;
            User& user = users[static_cast<std::size_t>(function.source)];
            if (user.function == nullptr) {
                user = {.function = &function, .stage = &source.stages[place]};
            }
        }
    }

    std::vector<std::size_t> sources;
    for (std::size_t index = 0; index < package.sources.size(); ++index) {
        if (package.sources[index].target == Package::Target::Dxil) {
            sources.push_back(index);
        }
    }
    std::vector<std::vector<Diagnostic>> failures(sources.size());
    // clang-format off
    pool.run(sources.size(), [&](std::size_t place) {
        Package::Source& compiled = package.sources[sources[place]];
        const User& user = users[sources[place]];
        try {
            const std::string code = compiled.code.read();
            const auto make = [&code, &user, sourceMap] { return build(code, user.function->entry, user.function->profile, sourceMap); };
            const StageCache::Bytes container = cache.take(StageCache::Step::Dxil, describe(code, *user.function, sourceMap), make);
            compiled.code = PackedCode(std::string_view(reinterpret_cast<const char*>(container.data()), container.size()));
        } catch (const std::runtime_error& error) {
            failures[place] = Translation::fail(source, *user.stage, Package::Target::Dxil, "DXC", error.what()).getDiagnostics();
        }
    });
    // clang-format on

    std::vector<Diagnostic> errors;
    for (const std::vector<Diagnostic>& failure : failures) {
        errors.insert(errors.end(), failure.begin(), failure.end());
    }
    if (!errors.empty()) {
        throw CompileError(std::move(errors));
    }
}

// Everything that decides the container of a source.
StageCache::Bytes DxilCompiler::describe(const std::string& code, const Package::Function& function, bool sourceMap) {
    ByteWriter inputs;
    inputs.writeString(function.entry);
    inputs.writeString(function.profile);
    inputs.writeByte(sourceMap ? 1 : 0);
    inputs.writeBytes({reinterpret_cast<const std::uint8_t*>(code.data()), code.size()});
    return std::move(inputs.getBytes());
}

StageCache::Bytes DxilCompiler::build(const std::string& code, std::string_view entry, std::string_view profile, bool sourceMap) {
    IDxcCompiler3* created = nullptr;
    if (FAILED(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&created)))) {
        throw std::runtime_error("The library of DXC could not start a compiler.");
    }
    const Owned<IDxcCompiler3> compiler(created);

    const std::wstring wideEntry = widen(entry);
    const std::wstring wideProfile = widen(profile);
    std::vector<LPCWSTR> arguments = {L"-E", wideEntry.c_str(), L"-T", wideProfile.c_str(), L"-O3", L"-WX"};
    if (sourceMap) {
        arguments.insert(arguments.end(), {L"-Zi", L"-Qembed_debug"});
    } else {
        arguments.insert(arguments.end(), {L"-Qstrip_debug", L"-Qstrip_reflect"});
    }

    const DxcBuffer buffer{.Ptr = code.data(), .Size = code.size(), .Encoding = DXC_CP_UTF8};
    IDxcResult* compiled = nullptr;
    if (FAILED(compiler->Compile(&buffer, arguments.data(), static_cast<UINT32>(arguments.size()), nullptr, IID_PPV_ARGS(&compiled)))) {
        throw std::runtime_error("The library of DXC could not run the compilation.");
    }
    const Owned<IDxcResult> result(compiled);

    HRESULT status = S_OK;
    result->GetStatus(&status);
    if (FAILED(status)) {
        IDxcBlobUtf8* messages = nullptr;
        result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&messages), nullptr);
        const Owned<IDxcBlobUtf8> errors(messages);
        if (errors == nullptr || errors->GetStringLength() == 0) {
            throw std::runtime_error("The compilation failed without a message.");
        }
        throw std::runtime_error(std::string(errors->GetStringPointer(), errors->GetStringLength()));
    }

    IDxcBlob* object = nullptr;
    result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr);
    const Owned<IDxcBlob> container(object);
    if (container == nullptr) {
        throw std::runtime_error("The compilation gave no container.");
    }
    const auto* bytes = static_cast<const std::uint8_t*>(container->GetBufferPointer());
    return {bytes, bytes + container->GetBufferSize()};
}

std::wstring DxilCompiler::widen(std::string_view text) {
    return {text.begin(), text.end()};
}

} // namespace haylen::shaderc
