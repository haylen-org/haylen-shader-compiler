#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <ostream>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "MetalTranslator.hpp"
#include "ThreadPool.hpp"
#include "ToolProcess.hpp"
#include "haylen/shaderc/Compiler.hpp"
#include "haylen/shaderc/PackageWriter.hpp"
#include "support/Sha256.hpp"
#include "support/TargetValidator.hpp"

namespace haylen::shaderc::test {

// A shader of `tests/data/shaders`, which compiles with the variants it declares.
struct Shader {
    std::filesystem::path file;
    std::string name;

    // Shows the shader by its name in the output of the tests.
    friend void PrintTo(const Shader& shader, std::ostream* stream) {
        *stream << shader.name;
    }
};

// Compiles the shaders that together use every part of the language, each one for every target, and checks the code of each target with a compiler or a validator of its shading language.
class ShadersTest : public ::testing::TestWithParam<Shader> {
  public:
    static std::vector<Shader> list() {
        std::vector<Shader> shaders;
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder())) {
            if (entry.is_regular_file()) {
                shaders.push_back({.file = entry.path(), .name = entry.path().stem().string()});
            }
        }
        std::ranges::sort(shaders, {}, &Shader::name);
        return shaders;
    }

    static std::string nameOf(const ::testing::TestParamInfo<Shader>& parameter) {
        return parameter.param.name;
    }

  protected:
    // The Metal compiler compiles the files of one call one after another, so the distinct sources of a shader compile in groups of this size on the threads of the machine.
    static constexpr std::size_t kMetalGroup = 64;

    // Sources of Metal that one call of the Metal compiler checks with the minor version of the language that they take.
    struct MetalGroup {
        int minor = 0;
        std::vector<std::string> sources;
    };

    // A check of the code of one target, which names the first program that uses that code.
    struct Check {
        std::string program;
        std::function<std::string()> validate;
    };

    // A distinct code of a stage, with the first program that uses it.
    struct DistinctStage {
        std::string program;
        const Package::Function* function = nullptr;
    };

    Compiler compiler;

    Package compileShader(std::vector<Package::Target> targets = {}) const {
        return compiler.compile({.input = GetParam().file, .includes = {folder() / "include"}, .targets = std::move(targets)});
    }

    static std::string sourceOf(const Package& package, const Package::Function& function) {
        return package.sources[static_cast<std::size_t>(function.source)].code.read();
    }

    // The variants of a shader share most of their code, and every tool but the linker of GLSL reads one stage at a time, so every distinct code of a stage is checked once, in the programs that hold code of the target.
    static void expectValidStages(const Package& package, Package::Target target, const std::function<std::string(const Package::Function&)>& validate) {
        std::vector<Check> checks;
        for (const DistinctStage& stage : listDistinctStages(package, target)) {
            checks.push_back({.program = stage.program, .validate = [&validate, function = stage.function] { return validate(*function); }});
        }
        runChecks(checks, target);
    }

    static std::vector<DistinctStage> listDistinctStages(const Package& package, Package::Target target) {
        std::set<std::tuple<int, std::string, std::string>> seen;
        std::vector<DistinctStage> stages;
        for (const Package::Program& program : package.programs) {
            const auto found = std::ranges::find(program.targets, target, &Package::Code::target);
            if (found == program.targets.end()) {
                continue;
            }
            for (const Package::Stage stage : Package::stagesOf(program.kind)) {
                const Package::Function& function = found->getFunction(stage);
                if (seen.emplace(function.source, function.entry, function.profile).second) {
                    stages.push_back({.program = program.name, .function = &function});
                }
            }
        }
        return stages;
    }

    // Lists the SHA-256 of the package and of each of its codes in the folder "packages" of the build, which CI compares between the systems, so a difference names the target it comes from.
    static void listPackage(const Package& package) {
        const std::vector<std::uint8_t> bytes = PackageWriter::write(package);
        std::string list = std::format("package {}\n", Sha256::of({reinterpret_cast<const char*>(bytes.data()), bytes.size()}));
        for (const Package::Source& source : package.sources) {
            list += std::format("{} {}\n", Package::targetName(source.target), Sha256::of(source.code.read()));
        }
        std::filesystem::create_directories(HAYLEN_SHADERC_TEST_PACKAGES);
        ToolProcess::writeFile(std::filesystem::path(HAYLEN_SHADERC_TEST_PACKAGES) / (GetParam().name + ".txt"), list);
    }

    // The linker of GLSL matches the outputs of the vertex stage to the inputs of the fragment stage, so every distinct pair of vertex and fragment code, or every distinct compute code, of the programs that hold code of the target is checked once.
    static void expectValidPairs(const Package& package, Package::Target target, const std::function<std::string(const Package::Program&, const Package::Code&)>& validate) {
        std::set<std::tuple<int, int, int>> seen;
        std::vector<Check> checks;
        for (const Package::Program& program : package.programs) {
            const auto found = std::ranges::find(program.targets, target, &Package::Code::target);
            if (found == program.targets.end()) {
                continue;
            }
            const Package::Code& code = *found;
            if (seen.insert({code.vertex.source, code.fragment.source, code.compute.source}).second) {
                checks.push_back({.program = program.name, .validate = [&validate, &program, &code] { return validate(program, code); }});
            }
        }
        runChecks(checks, target);
    }

    // The checks run on the threads of the machine.
    static void runChecks(const std::vector<Check>& checks, Package::Target target) {
        std::vector<std::string> errors(checks.size());
        ThreadPool pool(0);
        pool.run(checks.size(), [&checks, &errors](std::size_t index) { errors[index] = checks[index].validate(); });
        for (std::size_t index = 0; index < checks.size(); ++index) {
            EXPECT_EQ(errors[index], "") << checks[index].program << " " << Package::targetName(target);
        }
    }

    static std::string validateStage(const Package& package, Package::Target target, const Package::Function& function) {
        const std::string code = sourceOf(package, function);
        if (target == Package::Target::Spirv) {
            return TargetValidator::validateSpirv(code);
        }
        // The validator of DXC checked every DXIL container before DXC signed it.
        if (target == Package::Target::Dxil) {
            return code.starts_with("DXBC") && code.find(function.entry) != std::string::npos ? "" : "The code is no DXIL container of the entry point of its stage.";
        }
        if (code.find(function.entry + "(") == std::string::npos) {
            return "The code does not define the entry point of its stage.";
        }
        if (target == Package::Target::Wgsl) {
            return TargetValidator::validateWgsl(code);
        }
        return {};
    }

    static std::string validateLinked(const Package& package, const Package::Program& program, const Package::Code& code) {
        if (program.kind == Package::Kind::Compute) {
            const std::string compute = sourceOf(package, code.compute);
            if (compute.find(code.compute.entry + "(") == std::string::npos) {
                return "The code does not define the entry point of its stage.";
            }
            return TargetValidator::validateGlslCompute(compute);
        }
        const std::string vertex = sourceOf(package, code.vertex);
        const std::string fragment = sourceOf(package, code.fragment);
        if (vertex.find(code.vertex.entry + "(") == std::string::npos || fragment.find(code.fragment.entry + "(") == std::string::npos) {
            return "The code does not define the entry points of its stages.";
        }
        return TargetValidator::validateGlsl(vertex, fragment);
    }

  private:
    static std::filesystem::path folder() {
        return std::filesystem::path(HAYLEN_SHADERC_TEST_DATA) / "shaders";
    }
};

TEST_P(ShadersTest, CompilesForEveryTargetAndPassesGlslangTintAndTheSpirvValidator) {
    const Package package = compileShader();

    std::set<std::pair<std::string_view, std::uint64_t>> keys;
    for (const Package::Program& program : package.programs) {
        EXPECT_TRUE(keys.emplace(program.program, program.key).second) << program.name;
        ASSERT_TRUE(Package::holdsItsTargets(program, Package::kTargets)) << program.name;
    }
    for (const Package::Target target : Package::kTargets) {
        if (Package::isGlsl(target)) {
            expectValidPairs(package, target, [&package](const Package::Program& program, const Package::Code& code) { return validateLinked(package, program, code); });
        } else {
            expectValidStages(package, target, [&package, target](const Package::Function& function) { return validateStage(package, target, function); });
        }
    }
    listPackage(package);
}

TEST_P(ShadersTest, PassesTheMetalCompilerWhenItIsInstalled) {
    if (!TargetValidator::canValidateMetal()) {
        GTEST_SKIP() << "The Metal toolchain of Xcode is not installed, so the Metal sources are not compiled.";
    }
    const Package package = compileShader({Package::Target::MslMacos, Package::Target::MslIos});

    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos}) {
        std::map<int, std::set<int>> indices;
        for (const Package::Program& program : package.programs) {
            const Package::Code& code = *std::ranges::find(program.targets, target, &Package::Code::target);
            const auto minor = static_cast<int>(MetalTranslator::chooseMinor(program.requirements, target));
            for (const Package::Stage stage : Package::stagesOf(program.kind)) {
                indices[minor].insert(code.getFunction(stage).source);
            }
        }
        std::vector<MetalGroup> groups;
        for (const auto& [minor, sources] : indices) {
            for (const int index : sources) {
                if (groups.empty() || groups.back().minor != minor || groups.back().sources.size() == kMetalGroup) {
                    groups.push_back({.minor = minor});
                }
                groups.back().sources.push_back(package.sources[static_cast<std::size_t>(index)].code.read());
            }
        }

        std::vector<std::string> errors(groups.size());
        ThreadPool pool(0);
        pool.run(groups.size(), [&groups, &errors, target](std::size_t index) { errors[index] = TargetValidator::validateMetal(groups[index].sources, target, groups[index].minor); });
        for (const std::string& error : errors) {
            EXPECT_EQ(error, "") << Package::targetName(target);
        }
    }
}

TEST_P(ShadersTest, PassesFxcWhenItIsInstalled) {
    if (!TargetValidator::canValidateHlsl()) {
        GTEST_SKIP() << "The HLSL compiler \"fxc\" is not on the path, so the HLSL sources are not compiled.";
    }
    // The variants that need a view index or subgroup functions, which HLSL 5 lacks, compile for SPIR-V alone, and fxc checks every other variant.
    const Package package = compileShader({Package::Target::Hlsl5, Package::Target::Spirv});

    expectValidStages(package, Package::Target::Hlsl5, [&package](const Package::Function& function) { return TargetValidator::validateHlsl(sourceOf(package, function), function.profile, function.entry); });
}

INSTANTIATE_TEST_SUITE_P(Every, ShadersTest, ::testing::ValuesIn(ShadersTest::list()), ShadersTest::nameOf);

} // namespace haylen::shaderc::test
