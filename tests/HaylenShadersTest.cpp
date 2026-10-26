#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "VaryingPacker.hpp"
#include "haylen/shaderc/Compiler.hpp"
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
    // The caster variants of the surfaces of 3D draw depth alone into shadow maps unless they also write the moments of the variance filters or what a transparent surface lets through into the transmittance map, the clear of a tile of the shadow atlas writes depth alone, and every other program of the engine and the samples writes colors.
    static constexpr std::string_view kDepthOnlyFeature = "_caster";
    static constexpr std::string_view kMomentsFeature = "_moments";
    static constexpr std::string_view kTransmittanceFeature = "_transmittance";
    static constexpr std::string_view kTileClear = "shadowtiles3d_clear";

    [[nodiscard]] static bool writesDepthAlone(const Package::Program& program) {
        const bool caster = program.name.find(kDepthOnlyFeature) != std::string::npos;
        const bool writesColors = program.name.find(kMomentsFeature) != std::string::npos || program.name.find(kTransmittanceFeature) != std::string::npos;
        return (caster && !writesColors) || program.name == kTileClear;
    }

    Compiler compiler;

    Package compileShader() const {
        const HaylenShader& shader = GetParam();
        return compiler.compile({.input = shader.file, .includes = {std::filesystem::path(HAYLEN_SHADERC_TEST_DATA) / "engine" / "include"}});
    }

    static const std::string& sourceOf(const Package& package, const Package::Function& function) {
        return package.sources[static_cast<std::size_t>(function.source)].code;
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

    for (const Package::Program& program : package.programs) {
        ASSERT_EQ(program.targets.size(), Package::kTargets.size());
        EXPECT_EQ(program.targets.front().layout.outputs == 0, writesDepthAlone(program)) << program.name;
        for (const Package::Code& code : program.targets) {
            if (code.target == Package::Target::Spirv) {
                EXPECT_EQ(TargetValidator::validateSpirv(sourceOf(package, code.vertex)), "") << program.name;
                EXPECT_EQ(TargetValidator::validateSpirv(sourceOf(package, code.fragment)), "") << program.name;
                continue;
            }
            EXPECT_NE(sourceOf(package, code.vertex).find(code.vertex.entry + "("), std::string::npos);
            EXPECT_NE(sourceOf(package, code.fragment).find(code.fragment.entry + "("), std::string::npos);
            if (Package::isGlsl(code.target)) {
                EXPECT_EQ(TargetValidator::validateGlsl(sourceOf(package, code.vertex), sourceOf(package, code.fragment)), "") << program.name << " " << Package::targetName(code.target);
            } else if (code.target == Package::Target::Wgsl) {
                EXPECT_EQ(TargetValidator::validateWgsl(sourceOf(package, code.vertex)), "") << program.name;
                EXPECT_EQ(TargetValidator::validateWgsl(sourceOf(package, code.fragment)), "") << program.name;
            }
        }
    }
}

TEST_P(HaylenShadersTest, PassesTheMetalCompilerWhenItIsInstalled) {
    if (!TargetValidator::canValidateMetal()) {
        GTEST_SKIP() << "The Metal toolchain of Xcode is not installed, so the Metal sources are not compiled.";
    }
    const Package package = compileShader();

    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos}) {
        std::set<int> indices;
        for (const Package::Program& program : package.programs) {
            const Package::Code& code = *std::ranges::find(program.targets, target, &Package::Code::target);
            indices.insert(code.vertex.source);
            indices.insert(code.fragment.source);
        }
        std::vector<std::string> sources;
        for (const int index : indices) {
            sources.push_back(package.sources[static_cast<std::size_t>(index)].code);
        }
        EXPECT_EQ(TargetValidator::validateMetal(sources, target), "") << Package::targetName(target);
    }
}

TEST_P(HaylenShadersTest, PassesFxcWhenItIsInstalled) {
    if (!TargetValidator::canValidateHlsl()) {
        GTEST_SKIP() << "The HLSL compiler \"fxc\" is not on the path, so the HLSL sources are not compiled.";
    }
    const Package package = compileShader();

    for (const Package::Program& program : package.programs) {
        const Package::Code& code = *std::ranges::find(program.targets, Package::Target::Hlsl5, &Package::Code::target);
        EXPECT_EQ(TargetValidator::validateHlsl(sourceOf(package, code.vertex), code.vertex.profile, code.vertex.entry), "") << program.name;
        EXPECT_EQ(TargetValidator::validateHlsl(sourceOf(package, code.fragment), code.fragment.profile, code.fragment.entry), "") << program.name;
    }
}

INSTANTIATE_TEST_SUITE_P(Haylen, HaylenShadersTest, ::testing::ValuesIn(HaylenShadersTest::list()), HaylenShadersTest::nameOf);

TEST(HaylenEngineShadersTest, CompilesEveryVariantOfTheMeshesOf3DWithItsKey) {
    const Compiler compiler;
    const std::filesystem::path data = HAYLEN_SHADERC_TEST_DATA;
    const Package package = compiler.compile({.input = data / "engine" / "3d" / "mesh3d.glsl", .includes = {data / "engine" / "include"}, .targets = {Package::Target::Glsl430}});

    EXPECT_EQ(package.programs.size(), 2952U);
    std::set<std::uint64_t> keys;
    for (const Package::Program& program : package.programs) {
        EXPECT_EQ(program.program, "surface3d");
        EXPECT_TRUE(keys.insert(program.key).second) << program.name;
    }
    const auto lit = std::ranges::find(package.programs, "surface3d_maps_lit_normal_tangent_color_mask_shadows_occlusion_logdepth", &Package::Program::name);
    ASSERT_NE(lit, package.programs.end());
    std::vector<std::string> features;
    for (std::size_t feature = 0; feature < package.features.size(); ++feature) {
        if ((lit->key & (std::uint64_t{1} << feature)) != 0) {
            features.push_back(package.features[feature].name);
        }
    }
    EXPECT_EQ(features, (std::vector<std::string>{"maps", "lit", "normal", "tangent", "color", "mask", "shadows", "occlusion", "logdepth"}));
}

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
            for (const Package::Block& block : program.targets.front().layout.blocks) {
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
    const Package package = compiler.compile({.input = std::filesystem::path(HAYLEN_SHADERC_TEST_DATA) / "engine" / "light.glsl", .targets = {Package::Target::Wgsl}});

    const Package::Layout& layout = package.programs.at(0).targets.front().layout;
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
    const Package package = compiler.compile({.input = data / "engine" / "sprite.glsl", .includes = {data / "engine" / "include"}, .targets = {Package::Target::Glsl300es}});

    const Package::Layout& layout = std::ranges::find(package.programs, "sprite_batch_lit", &Package::Program::name)->targets.front().layout;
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
    const Package package = compiler.compile({.input = data / "engine" / "sprite.glsl", .includes = {data / "engine" / "include"}, .targets = {Package::Target::MslIos}});

    // The A8 and A10X GPUs bind textures from 0 to 30 and samplers from 0 to 15, while the batch reads its last texture at slot 31.
    const Package::Program& program = *std::ranges::find(package.programs, "sprite_batch_lit", &Package::Program::name);
    const Package::Code& code = program.targets.at(0);
    ASSERT_TRUE(code.textures.contains(31));
    for (const Package::Texture& texture : code.layout.textures) {
        const auto before = std::ranges::count_if(code.layout.textures, [&texture](const Package::Texture& other) { return other.stage == texture.stage && other.slot < texture.slot; });
        EXPECT_EQ(code.textures.at(texture.slot).binding, before) << texture.name;
        EXPECT_LE(code.textures.at(texture.slot).binding, 30) << texture.name;
    }
    for (const Package::Sampler& sampler : code.layout.samplers) {
        EXPECT_LE(code.samplers.at(sampler.slot).binding, 15) << sampler.name;
    }
}

// The text programs hand their fragment stage the most values of the engine, which fit the 15 rows that OpenGL ES 3.0 and WebGL2 guarantee once GLSL ES packs the scalars beside the vectors.
TEST(HaylenEngineShadersTest, FitsTheInputsOfTheTextProgramsIntoTheRowsThatOpenGlEsGuarantees) {
    const Compiler compiler;
    const std::filesystem::path data = HAYLEN_SHADERC_TEST_DATA;
    const Package package = compiler.compile({.input = data / "engine" / "text.glsl", .includes = {data / "engine" / "include"}, .targets = {Package::Target::Spirv}});

    // The gradient programs declare 15 inputs and read 8 vec4, a vec3, 2 vec2 and 2 floats of them, and only what a stage reads counts: the vectors take 11 rows, the flat float joins the flat vec3 and the smooth one a smooth vec2.
    constexpr int kTextRows = 11;
    int most = 0;
    for (const Package::Program& program : package.programs) {
        const std::optional<std::vector<std::uint32_t>> fragment = SpirvModule::decode(package.sources.at(static_cast<std::size_t>(program.targets.at(0).fragment.source)).code);
        ASSERT_TRUE(fragment.has_value()) << program.name;
        const int rows = VaryingPacker::countRows(*fragment);
        EXPECT_LE(rows, VaryingPacker::kFragmentInputRows) << program.name;
        most = std::max(most, rows);
    }
    EXPECT_EQ(most, kTextRows);
}

} // namespace haylen::shaderc::test
