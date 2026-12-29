#include "support/TargetValidator.hpp"

#include <cstdint>
#include <format>
#include <optional>
#include <vector>

#include <glslang/Include/PoolAlloc.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <spirv-tools/libspirv.hpp>
#include <src/tint/lang/wgsl/reader/reader.h>

#include "ToolProcess.hpp"
#include "support/SpirvModule.hpp"
#include "support/TemporaryFolder.hpp"

namespace haylen::shaderc::test {

std::string TargetValidator::validateGlsl(const std::string& vertex, const std::string& fragment) {
    // The sources state their own version and profile, and linking them checks that the outputs of the vertex stage feed the inputs of the fragment stage.
    glslang::InitializeProcess();
    std::string log;
    {
        glslang::TShader vertexShader(EShLangVertex);
        glslang::TShader fragmentShader(EShLangFragment);
        glslang::TProgram program;
        const char* vertexText = vertex.c_str();
        const char* fragmentText = fragment.c_str();
        vertexShader.setStrings(&vertexText, 1);
        fragmentShader.setStrings(&fragmentText, 1);
        for (glslang::TShader* shader : {&vertexShader, &fragmentShader}) {
            if (!shader->parse(GetDefaultResources(), 100, false, EShMsgDefault)) {
                log += shader->getInfoLog();
            }
            program.addShader(shader);
        }
        if (log.empty() && !program.link(EShMsgDefault)) {
            log += program.getInfoLog();
        }
    }

    // The shaders and the program leave the thread on their pools of memory, which are gone now.
    glslang::SetThreadPoolAllocator(nullptr);
    glslang::FinalizeProcess();
    return log;
}

std::string TargetValidator::validateGlslCompute(const std::string& compute) {
    glslang::InitializeProcess();
    std::string log;
    {
        glslang::TShader shader(EShLangCompute);
        glslang::TProgram program;
        const char* text = compute.c_str();
        shader.setStrings(&text, 1);
        if (!shader.parse(GetDefaultResources(), 100, false, EShMsgDefault)) {
            log += shader.getInfoLog();
        }
        program.addShader(&shader);
        if (log.empty() && !program.link(EShMsgDefault)) {
            log += program.getInfoLog();
        }
    }

    // The shader and the program leave the thread on their pools of memory, which are gone now.
    glslang::SetThreadPoolAllocator(nullptr);
    glslang::FinalizeProcess();
    return log;
}

std::string TargetValidator::validateWgsl(const std::string& source) {
    // The code takes the extensions of the features that a WebGPU device may have, such as subgroups.
    const tint::Source::File file("shader.wgsl", source);
    const tint::Program program = tint::wgsl::reader::Parse(&file, {.allowed_features = tint::wgsl::AllowedFeatures::Everything()});
    return program.IsValid() ? std::string() : program.Diagnostics().Str();
}

std::string TargetValidator::validateSpirv(const std::string& source) {
    const std::optional<std::vector<std::uint32_t>> words = SpirvModule::decode(source);
    if (!words) {
        return "The source is not made of whole SPIR-V words.";
    }
    std::string log;
    spvtools::SpirvTools tools(SPV_ENV_VULKAN_1_1);
    // clang-format off
    tools.SetMessageConsumer([&log](spv_message_level_t, const char*, const spv_position_t& position, const char* message) {
        log += std::format("Word {}: {}\n", position.index, message);
    });
    // clang-format on
    return tools.Validate(*words) ? std::string() : log;
}

bool TargetValidator::canValidateMetal() {
    // A shader that every Metal compiler accepts tells a missing toolchain from an invalid source.
    static const bool installed = compileMetal({"#include <metal_stdlib>\nusing namespace metal;\nfragment float4 probe() { return float4(1.0); }\n"}, Package::Target::MslMacos, 0).empty();
    return installed;
}

std::string TargetValidator::validateMetal(const std::vector<std::string>& sources, Package::Target target, int minor) {
    return compileMetal(sources, target, minor);
}

bool TargetValidator::hasAppleSdk(const std::string& sdk) {
#ifdef __APPLE__
    std::string output;
    return canValidateMetal() && runTool({"xcrun", "--sdk", sdk, "--show-sdk-path"}, output);
#else
    static_cast<void>(sdk);
    return false;
#endif
}

std::string TargetValidator::compileMetal(const std::vector<std::string>& sources, Package::Target target, int minor) {
#ifdef __APPLE__
    // The compiler writes the object of every file next to it, in the folder that "-working-directory" names.
    const TemporaryFolder folder;
    const std::string sdk = target == Package::Target::MslMacos ? "macosx" : target == Package::Target::MslIos ? "iphoneos" : "iphonesimulator";
    const std::string standard = std::format("-std={}-metal2.{}", target == Package::Target::MslMacos ? "macos" : "ios", minor);
    std::vector<std::string> arguments{"xcrun", "-sdk", sdk, "metal", standard, "-Werror", "-working-directory", folder.getPath().string(), "-c"};
    for (std::size_t index = 0; index < sources.size(); ++index) {
        const std::string name = std::format("stage{}.metal", index);
        folder.write(name, sources[index]);
        arguments.push_back(name);
    }
    std::string output;
    if (runTool(arguments, output)) {
        return {};
    }
    return output.empty() ? std::string("The Metal compiler failed without a message.") : output;
#else
    static_cast<void>(sources);
    static_cast<void>(target);
    static_cast<void>(minor);
    return "The Metal compiler runs only on macOS.";
#endif
}

bool TargetValidator::canValidateHlsl() {
#ifdef _WIN32
    // clang-format off
    static const bool installed = [] {
        std::string output;
        return runTool({"where", "fxc"}, output);
    }();
    // clang-format on
    return installed;
#else
    return false;
#endif
}

std::string TargetValidator::validateHlsl(const std::string& source, const std::string& profile, const std::string& entry) {
    const TemporaryFolder folder;
    const std::filesystem::path file = folder.write("stage.hlsl", source);
    std::string output;
    if (runTool({"fxc", "/nologo", "/T", profile, "/E", entry, "/Fo", (folder.getPath() / "stage.cso").string(), file.string()}, output)) {
        return {};
    }
    return output.empty() ? std::string("The HLSL compiler failed without a message.") : output;
}

// The tools run through the process runner of the compiler, which hands a tool its log alone, since "fxc" cannot open a source while a tool that another thread started holds a handle that writes it.
bool TargetValidator::runTool(const std::vector<std::string>& arguments, std::string& output) {
    const TemporaryFolder folder;
    const std::filesystem::path log = folder.getPath() / "output.txt";
    const bool succeeded = ToolProcess::run(arguments, log);
    output = ToolProcess::readFile(log);
    return succeeded;
}

} // namespace haylen::shaderc::test
