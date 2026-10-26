#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "MetalTranslator.hpp"
#include "ThreadPool.hpp"
#include "VaryingPacker.hpp"
#include "haylen/shaderc/Compiler.hpp"
#include "support/Sha256.hpp"
#include "support/SpirvModule.hpp"
#include "support/TargetValidator.hpp"

namespace haylen::shaderc::test {

// A shader of the Haylen engine or of its samples, which compiles with the variants it declares.
struct HaylenShader {
    std::filesystem::path file;
    std::string name;

    // Shows the shader by its name in the output of the tests.
    friend void PrintTo(const HaylenShader& shader, std::ostream* stream) {
        *stream << shader.name;
    }
};

class HaylenShadersTest : public ::testing::TestWithParam<HaylenShader> {
  public:
    static std::vector<HaylenShader> list() {
        const std::filesystem::path data = HAYLEN_SHADERC_TEST_DATA;
        std::vector<HaylenShader> shaders;
        for (const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator(data / "engine")) {
            if (isProgram(entry.path())) {
                const std::string relative = std::filesystem::relative(entry.path(), data / "engine").replace_extension().generic_string();
                shaders.push_back({.file = entry.path(), .name = "engine_" + identifier(relative)});
            }
        }
        for (const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator(data / "samples")) {
            if (isProgram(entry.path())) {
                const std::string relative = std::filesystem::relative(entry.path(), data / "samples").replace_extension().generic_string();
                shaders.push_back({.file = entry.path(), .name = "samples_" + identifier(relative)});
            }
        }
        std::ranges::sort(shaders, {}, &HaylenShader::name);
        return shaders;
    }

    static std::string nameOf(const ::testing::TestParamInfo<HaylenShader>& parameter) {
        return parameter.param.name;
    }

  protected:
    // The caster variants of the surfaces of 3D draw depth alone into shadow maps unless they also write the moments of the variance filters or what a transparent surface lets through into the transmittance map, the clear of a tile of the shadow atlas, the copy of the depth of the screen shadows and their shadow volumes write depth or stencil alone, and every other program of the engine and the samples writes colors.
    static constexpr std::string_view kDepthOnlyFeature = "_caster";
    static constexpr std::string_view kMomentsFeature = "_depthmoments";
    static constexpr std::string_view kTransmittanceFeature = "_transmittance";
    static constexpr std::array<std::string_view, 3> kDepthPrograms = {"shadowtiles3d_clear", "screenshadows3d_depth", "screenshadows3d_volume"};

    // The Metal compiler compiles the files of one call one after another, so the distinct sources of a shader compile in groups of this size on the threads of the machine.
    static constexpr std::size_t kMetalGroup = 64;

    [[nodiscard]] static bool writesDepthAlone(const Package::Program& program) {
        const bool caster = program.name.find(kDepthOnlyFeature) != std::string::npos;
        const bool writesColors = program.name.find(kMomentsFeature) != std::string::npos || program.name.find(kTransmittanceFeature) != std::string::npos;
        return (caster && !writesColors) || std::ranges::find(kDepthPrograms, program.program) != kDepthPrograms.end();
    }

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
        const HaylenShader& shader = GetParam();
        return compiler.compile({.input = shader.file, .includes = {std::filesystem::path(HAYLEN_SHADERC_TEST_DATA) / "engine" / "include"}, .targets = std::move(targets)});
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

    // Lists the HLSL of every stage of every program in the order of the package, which CI compares between the systems, since fxc reads the same HLSL the same way on all of them.
    static void listHlsl(const Package& package) {
        std::map<int, std::string> digests;
        std::string list;
        for (const Package::Program& program : package.programs) {
            const auto found = std::ranges::find(program.targets, Package::Target::Hlsl5, &Package::Code::target);
            if (found == program.targets.end()) {
                continue;
            }
            for (const Package::Stage stage : Package::stagesOf(program.kind)) {
                const Package::Function& function = found->getFunction(stage);
                const auto [digest, added] = digests.try_emplace(function.source);
                if (added) {
                    digest->second = Sha256::of(sourceOf(package, function));
                }
                list += std::format("{} {} {} {} {}\n", function.profile, function.entry, digest->second, Package::stageName(stage), program.name);
            }
        }
        writeList("hlsl", list);
    }

    // The lists of a run take one file for each shader in a folder of the build.
    static void writeList(std::string_view kind, std::string_view list) {
        const std::filesystem::path folder = std::filesystem::path(HAYLEN_SHADERC_TEST_LISTS) / kind;
        std::filesystem::create_directories(folder);
        std::ofstream stream(folder / (GetParam().name + ".txt"), std::ios::binary);
        stream << list;
        stream.close();
        ASSERT_TRUE(stream) << folder;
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
    static constexpr std::string_view kInclude = "@include ";

    // A shader outside the library of the engine compiles when it declares a program or includes a library that declares the program of every file that includes it, as the surfaces of 3D do.
    static bool isProgram(const std::filesystem::path& path) {
        const std::filesystem::path library = std::filesystem::path(HAYLEN_SHADERC_TEST_DATA) / "engine" / "include";
        if (path.extension() != ".glsl" || path.generic_string().starts_with(library.generic_string())) {
            return false;
        }
        const std::string text = read(path);
        if (declaresProgram(text)) {
            return true;
        }
        std::istringstream lines(text);
        std::string line;
        while (std::getline(lines, line)) {
            if (!line.starts_with(kInclude)) {
                continue;
            }
            const std::filesystem::path included = library / line.substr(kInclude.size());
            if (std::filesystem::is_regular_file(included) && declaresProgram(read(included))) {
                return true;
            }
        }
        return false;
    }

    static bool declaresProgram(const std::string& text) {
        return text.starts_with("@program") || text.find("\n@program") != std::string::npos;
    }

    static std::string read(const std::filesystem::path& path) {
        std::ifstream stream(path);
        return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    }

    static std::string identifier(std::string text) {
        std::ranges::replace_if(text, [](char character) { return !std::isalnum(static_cast<unsigned char>(character)); }, '_');
        return text;
    }
};

TEST_P(HaylenShadersTest, CompilesForEveryTargetAndPassesGlslangTintAndTheSpirvValidator) {
    const Package package = compileShader();

    std::set<std::pair<std::string_view, std::uint64_t>> keys;
    for (const Package::Program& program : package.programs) {
        EXPECT_TRUE(keys.emplace(program.program, program.key).second) << program.name;
        ASSERT_TRUE(Package::holdsItsTargets(program, Package::kTargets)) << program.name;
        if (program.kind == Package::Kind::Render) {
            EXPECT_EQ(program.targets.front().layout->outputs == 0, writesDepthAlone(program)) << program.name;
        }
    }
    for (const Package::Target target : Package::kTargets) {
        if (Package::isGlsl(target)) {
            expectValidPairs(package, target, [&package](const Package::Program& program, const Package::Code& code) { return validateLinked(package, program, code); });
        } else {
            expectValidStages(package, target, [&package, target](const Package::Function& function) { return validateStage(package, target, function); });
        }
    }
    listHlsl(package);
}

TEST_P(HaylenShadersTest, PassesTheMetalCompilerWhenItIsInstalled) {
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

// The jobs of CI divide the stages by their places in the list, so a new variant spreads over all of them, and each one lists what it checked and what it left to the others.
TEST_P(HaylenShadersTest, PassesFxcWhenItIsInstalled) {
    if (!TargetValidator::canValidateHlsl()) {
        GTEST_SKIP() << "The HLSL compiler \"fxc\" is not on the path, so the HLSL sources are not compiled.";
    }
    // The variants that need a view index or subgroup functions, which HLSL 5 lacks, compile for SPIR-V alone, and fxc checks every other variant.
    const Package package = compileShader({Package::Target::Hlsl5, Package::Target::Spirv});

    std::vector<Check> checks;
    std::string list;
    std::size_t place = 0;
    for (const DistinctStage& stage : listDistinctStages(package, Package::Target::Hlsl5)) {
        const Package::Function& function = *stage.function;
        const bool taken = place++ % HAYLEN_SHADERC_FXC_SHARES == HAYLEN_SHADERC_FXC_SHARE - 1;
        list += std::format("{} {} {} {}\n", taken ? "checked" : "left", function.profile, function.entry, Sha256::of(sourceOf(package, function)));
        if (taken) {
            checks.push_back({.program = stage.program, .validate = [&package, &function] { return TargetValidator::validateHlsl(sourceOf(package, function), function.profile, function.entry); }});
        }
    }
    runChecks(checks, Package::Target::Hlsl5);
    writeList("fxc", list);
}

INSTANTIATE_TEST_SUITE_P(Haylen, HaylenShadersTest, ::testing::ValuesIn(HaylenShadersTest::list()), HaylenShadersTest::nameOf);

// The surfaces of 3D read the members of the time of the world only where their hooks move with it, as the wind moves the foliage, so a renderer keeps a view of the others still while the time goes on, such as the ground of the stage of the samples.
TEST(HaylenEngineShadersTest, ReadsTheTimeOfTheWorldOnlyInTheSurfacesThatMoveWithIt) {
    const Compiler compiler;
    const std::filesystem::path data = HAYLEN_SHADERC_TEST_DATA;
    const std::set<std::string, std::less<>> time{"haylen_view_time", "haylen_view_previous_time", "haylen_draw_time"};
    // clang-format off
    const auto countTimeReads = [&compiler, &data, &time](const std::filesystem::path& input) {
        const Package package = compiler.compile({.input = input, .includes = {data / "engine" / "include"}, .targets = {Package::Target::Glsl430}});
        int reads = 0;
        for (const Package::Program& program : package.programs) {
            for (const Package::Block& block : program.targets.front().layout->blocks) {
                for (const Package::Member& member : block.members) {
                    reads += member.read && time.contains(member.name) ? 1 : 0;
                }
            }
        }
        return reads;
    };
    // clang-format on

    EXPECT_EQ(countTimeReads(data / "samples" / "stage-ground.glsl"), 0);
    EXPECT_GT(countTimeReads(data / "engine" / "3d" / "foliage3d.glsl"), 0);
}

TEST(HaylenEngineShadersTest, KeepsTheTypesOfTheLightTextures) {
    const Compiler compiler;
    const Package package = compiler.compile({.input = std::filesystem::path(HAYLEN_SHADERC_TEST_DATA) / "engine" / "2d" / "light.glsl", .targets = {Package::Target::Wgsl}});

    const Package::Layout& layout = *package.programs.at(0).targets.front().layout;
    const auto texture = std::ranges::find(layout.textures, "shadow_texture", &Package::Texture::name);
    const auto sampler = std::ranges::find(layout.samplers, "shadow_sampler", &Package::Sampler::name);
    ASSERT_NE(texture, layout.textures.end());
    ASSERT_NE(sampler, layout.samplers.end());
    EXPECT_EQ(texture->sampleType, Package::SampleType::UnfilterableFloat);
    EXPECT_EQ(sampler->type, Package::SamplerType::Nonfiltering);
}

TEST(HaylenEngineShadersTest, CompilesTheLitSpriteBatchWithFourOutputs) {
    const Compiler compiler;
    const std::filesystem::path data = HAYLEN_SHADERC_TEST_DATA;
    const Package package = compiler.compile({.input = data / "engine" / "2d" / "sprite.glsl", .includes = {data / "engine" / "include"}, .targets = {Package::Target::Glsl300es}});

    const Package::Layout& layout = *std::ranges::find(package.programs, "sprite_batch_lit", &Package::Program::name)->targets.front().layout;
    EXPECT_EQ(layout.outputs, 4);
    EXPECT_EQ(layout.attributes.size(), 11U);
    EXPECT_EQ(layout.textures.size(), 9U);
    EXPECT_EQ(layout.blocks.at(0).size, 80);
    const auto lit = std::ranges::find(layout.blocks, "haylen_lit_params", &Package::Block::name);
    ASSERT_NE(lit, layout.blocks.end());
    EXPECT_EQ(lit->slot, 7);
}

TEST(HaylenEngineShadersTest, BindsTheTexturesOfTheLitSpriteBatchWithinTheOldestAppleGpus) {
    const Compiler compiler;
    const std::filesystem::path data = HAYLEN_SHADERC_TEST_DATA;
    const Package package = compiler.compile({.input = data / "engine" / "2d" / "sprite.glsl", .includes = {data / "engine" / "include"}, .targets = {Package::Target::MslIos}});

    // The A8 and A10X GPUs bind textures from 0 to 30 and samplers from 0 to 15, while the batch reads its last texture at slot 31.
    const Package::Program& program = *std::ranges::find(package.programs, "sprite_batch_lit", &Package::Program::name);
    const Package::Code& code = program.targets.at(0);
    ASSERT_TRUE(code.textures.contains(31));
    for (const Package::Texture& texture : code.layout->textures) {
        const auto before = std::ranges::count_if(code.layout->textures, [&texture](const Package::Texture& other) { return other.stage == texture.stage && other.slot < texture.slot; });
        EXPECT_EQ(code.textures.at(texture.slot).binding, before) << texture.name;
        EXPECT_LE(code.textures.at(texture.slot).binding, 30) << texture.name;
    }
    for (const Package::Sampler& sampler : code.layout->samplers) {
        EXPECT_LE(code.samplers.at(sampler.slot).binding, 15) << sampler.name;
    }
}

// The text programs hand their fragment stage the most values of the engine, which fit the 15 rows that OpenGL ES 3.0 and WebGL2 guarantee once GLSL ES packs the scalars beside the vectors.
TEST(HaylenEngineShadersTest, FitsTheInputsOfTheTextProgramsIntoTheRowsThatOpenGlEsGuarantees) {
    const Compiler compiler;
    const std::filesystem::path data = HAYLEN_SHADERC_TEST_DATA;
    const Package package = compiler.compile({.input = data / "engine" / "2d" / "text.glsl", .includes = {data / "engine" / "include"}, .targets = {Package::Target::Spirv}});

    // The gradient programs declare 15 inputs and read 8 vec4, a vec3, 2 vec2 and 2 floats of them, and only what a stage reads counts: the vectors take 11 rows, the flat float joins the flat vec3 and the smooth one a smooth vec2.
    constexpr int kTextRows = 11;
    int most = 0;
    for (const Package::Program& program : package.programs) {
        const std::optional<std::vector<std::uint32_t>> fragment = SpirvModule::decode(package.sources.at(static_cast<std::size_t>(program.targets.at(0).fragment.source)).code.read());
        ASSERT_TRUE(fragment.has_value()) << program.name;
        const int rows = VaryingPacker::countRows(*fragment);
        EXPECT_LE(rows, VaryingPacker::kFragmentInputRows) << program.name;
        most = std::max(most, rows);
    }
    EXPECT_EQ(most, kTextRows);
}

} // namespace haylen::shaderc::test
