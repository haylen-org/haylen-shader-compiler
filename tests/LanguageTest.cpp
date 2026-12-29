#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "support/CompilerFixture.hpp"

namespace haylen::shaderc::test {

class LanguageTest : public CompilerFixture {
  protected:
    static constexpr std::string_view kStages = R"(@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end

@fs main_fs
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
)";

    static std::string withProgram(std::string_view text) {
        return std::string(text) + "\n@program main main_vs main_fs\n";
    }
};

TEST_F(LanguageTest, CompilesEveryProgramUnderItsName) {
    const Package package = compile(std::string(kStages) + "@program first main_vs main_fs\n@program second main_vs main_fs\n");

    ASSERT_EQ(package.programs.size(), 2U);
    EXPECT_EQ(package.name, "shader");
    EXPECT_EQ(package.programs[0].name, "first");
    EXPECT_EQ(package.programs[1].name, "second");
    EXPECT_EQ(package.programs[0].targets.size(), Package::kTargets.size());
}

TEST_F(LanguageTest, IgnoresTagsInComments) {
    const Package package = compile(withProgram(std::string("// @vs commented\n/* The tags below are text.\n@fs commented\n@end */\n") + std::string(kStages)));

    EXPECT_EQ(package.programs.size(), 1U);
}

TEST_F(LanguageTest, AllowsCommentsAfterTags) {
    const Package package = compile("@vs main_vs // The vertex stage.\nvoid main() {\n    gl_Position = vec4(0.0);\n}\n@end\n@fs main_fs\nout vec4 frag_color;\nvoid main() {\n    frag_color = vec4(1.0);\n}\n@end\n@program main main_vs main_fs // The program.\n");

    EXPECT_EQ(package.programs.size(), 1U);
}

TEST_F(LanguageTest, ReportsUnknownTags) {
    const std::vector<std::string> found = errors(withProgram("@vs main_vs\n  @vertex_stage\nvoid main() {}\n@end\n@fs main_fs\nvoid main() {}\n@end\n"));

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:2:3: error: The tag \"@vertex_stage\" does not exist. The tags are \"@vs\", \"@fs\", \"@cs\", \"@block\", \"@end\", \"@include\", \"@include_block\", \"@program\", \"@feature\", \"@constant\", \"@switch\", \"@variants\", \"@attributes\", \"@sample_type\", \"@sampler_type\", \"@property\" and \"@requires\"."});
}

TEST_F(LanguageTest, ReportsCodeOutsideSectionsOncePerGap) {
    const std::vector<std::string> found = errors(withProgram(std::string("// A comment is fine.\n  float stray;\nfloat other;\n") + std::string(kStages)));

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:2:3: error: Code outside a stage or a block is never compiled. Move it into an \"@vs\", \"@fs\", \"@cs\" or \"@block\" section."});
}

TEST_F(LanguageTest, ReportsSectionsWithoutEnd) {
    const std::vector<std::string> found = errors("@vs main_vs\nvoid main() {}\n");

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:1:1: error: The vertex stage \"main_vs\" has no \"@end\"."});
}

TEST_F(LanguageTest, ReportsSectionsThatStartInsideAnother) {
    const std::vector<std::string> found = errors(withProgram("@vs main_vs\nvoid main() {}\n@fs main_fs\nvoid main() {}\n@end\n"));

    EXPECT_EQ(found, (std::vector<std::string>{"shader.glsl:3:1: error: The vertex stage \"main_vs\" has no \"@end\" before this tag."}));
}

TEST_F(LanguageTest, ReportsEndWithoutSection) {
    const std::vector<std::string> found = errors(withProgram(std::string(kStages) + "@end\n"));

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:14:1: error: The tag \"@end\" has no stage or block to close."});
}

TEST_F(LanguageTest, ReportsWrongArguments) {
    const std::vector<std::string> found = errors(std::string(kStages) + "@block\n@end extra\n@block 2d_light\n@end\n@program main\n");

    const std::vector<std::string> expected = {
        "shader.glsl:14:1: error: The tag \"@block\" takes the name of the block, such as \"@block lighting\".",
        "shader.glsl:15:6: error: The tag \"@end\" takes no arguments.",
        "shader.glsl:16:8: error: The name \"2d_light\" is not an identifier. A name starts with a letter or an underscore and goes on with letters, digits and underscores.",
        "shader.glsl:18:1: error: The tag \"@program\" takes the name of the program and its vertex and fragment stages, such as \"@program sprite sprite_vs sprite_fs\", or its compute stage, such as \"@program blur blur_cs\".",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, ReportsTagsInTheWrongPlace) {
    const std::vector<std::string> found = errors(withProgram("@include_block shared\n@vs main_vs\n@include other.glsl\n@program inner main_vs main_fs\nvoid main() {}\n@end\n@fs main_fs\nvoid main() {}\n@end\n"));

    const std::vector<std::string> expected = {
        "shader.glsl:1:1: error: The tag \"@include_block\" is only allowed inside a stage or a block.",
        "shader.glsl:3:1: error: The tag \"@include\" is only allowed outside stages and blocks.",
        "shader.glsl:4:1: error: The tag \"@program\" is only allowed outside stages and blocks.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, ReportsNamesThatAreTaken) {
    const std::vector<std::string> found = errors(std::string(kStages) + "@fs main_vs\nvoid main() {}\n@end\n@program main main_vs main_fs\n");

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:14:5: error: The name \"main_vs\" is already the vertex stage declared at line 1 of \"shader.glsl\"."});
}

TEST_F(LanguageTest, ReportsProgramsWithWrongStages) {
    const std::vector<std::string> found = errors(std::string(kStages) + "@cs main_cs\nvoid main() {}\n@end\n@program swapped main_fs main_vs\n@program missing main_vs other_fs\n@program single main_vs\n@program mixed main_cs main_fs\n");

    const std::vector<std::string> expected = {
        "shader.glsl:17:18: error: The stage \"main_fs\" is a fragment stage, but the second name of \"@program\" is the vertex stage.", "shader.glsl:17:26: error: The stage \"main_vs\" is a vertex stage, but the third name of \"@program\" is the fragment stage.", "shader.glsl:18:26: error: There is no stage named \"other_fs\".", "shader.glsl:19:17: error: The stage \"main_vs\" is a vertex stage, but the only stage of \"@program\" is the compute stage.", "shader.glsl:20:16: error: The stage \"main_cs\" is a compute stage, but the second name of \"@program\" is the vertex stage.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, CompilesComputeProgramsForEveryTargetWithComputeStages) {
    const Package package = compile(std::string(kStages) + "@cs fill_cs\nlayout(local_size_x = 64) in;\nvoid main() {}\n@end\n@program draw main_vs main_fs\n@program fill fill_cs\n");

    ASSERT_EQ(package.programs.size(), 2U);
    EXPECT_EQ(package.programs[0].kind, Package::Kind::Render);
    EXPECT_EQ(package.programs[0].targets.size(), Package::kTargets.size());
    EXPECT_EQ(package.programs[1].kind, Package::Kind::Compute);
    EXPECT_EQ(package.programs[1].targets.size(), Package::kTargets.size() - 1);
    for (const Package::Code& code : package.programs[1].targets) {
        EXPECT_NE(code.target, Package::Target::Glsl300es);
        EXPECT_FALSE(code.compute.entry.empty()) << Package::targetName(code.target);
    }
}

TEST_F(LanguageTest, ReportsComputeProgramsThatNoTargetRuns) {
    const std::string source = std::string(kStages) + "@cs fill_cs\nvoid main() {}\n@end\n@program draw main_vs main_fs\n@program fill fill_cs\n";

    EXPECT_EQ(errors(source, {.targets = {Package::Target::Glsl300es}}), std::vector<std::string>{"shader.glsl:18:1: error: The program \"fill\" runs on none of the targets that compile, since \"glsl300es\" has no compute stage. Compile it for another target too."});
    EXPECT_EQ(compile(source, {.targets = {Package::Target::Glsl300es, Package::Target::Glsl310es}}).programs[1].targets.size(), 1U);
}

// A requirement travels with the block that gives it into every stage that includes the block, and the program takes the requirements of its stages.
TEST_F(LanguageTest, ProgramsTakeTheRequirementsOfTheirStages) {
    const Package package = compile(R"(@block sums
@requires subgroups
float total(float value) {
    return subgroupAdd(value);
}
@end
@vs main_vs
@requires multiview
in vec2 corner;
flat out uint view;
void main() {
    view = gl_ViewIndex;
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
@include_block sums
flat in uint view;
out vec4 frag_color;
void main() {
    frag_color = vec4(total(float(view)));
}
@end
@fs plain_fs
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
@program both main_vs main_fs
@program views main_vs plain_fs
)");

    ASSERT_EQ(package.programs.size(), 2U);
    EXPECT_EQ(package.programs[0].requirements, Package::requirementBit(Package::Requirement::Subgroups) | Package::requirementBit(Package::Requirement::Multiview));
    EXPECT_EQ(package.programs[1].requirements, Package::requirementBit(Package::Requirement::Multiview));
}

TEST_F(LanguageTest, ReportsRequirementsThatAStageCannotHave) {
    const std::vector<std::string> found = errors(R"(@vs main_vs
@requires subgroups
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@requires multiview
@requires waves
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
@program main main_vs main_fs
)");

    const std::vector<std::string> expected = {
        "shader.glsl:9:11: error: The requirement \"waves\" does not exist. The requirements are \"subgroups\", \"multiview\" and \"tileread\".",
        "shader.glsl:2:11: error: The vertex stage \"main_vs\" requires \"subgroups\", but only fragment and compute stages run subgroup functions.",
        "shader.glsl:8:11: error: The fragment stage \"main_fs\" requires \"multiview\", but only vertex stages read the view index. Read \"gl_ViewIndex\" in the vertex stage and hand it to the fragment stage as a \"flat\" output.",
    };
    EXPECT_EQ(found, expected);
}

// The colors of the pass reach only fragment stages, whose variants name the requirement wherever they read one, while a variant that reads none runs on every target.
TEST_F(LanguageTest, TileInputsNeedTheRequirementOfTheVariantsThatReadThem) {
    static constexpr std::string_view kSource = "@feature tiles HAYLEN_TILES\n@vs main_vs\n{}void main() {{\n    gl_Position = vec4(0.0);\n}}\n@end\n@fs main_fs\n{}#ifdef HAYLEN_TILES\nlayout(input_attachment_index=0, binding=0) uniform subpassInput light;\n#endif\nout vec4 frag_color;\nvoid main() {{\n    frag_color = vec4(1.0);\n#ifdef HAYLEN_TILES\n    frag_color = subpassLoad(light);\n#endif\n}}\n@end\n@program main main_vs main_fs\n@variants main [tiles]\n";
    const Compiler::Options options{.targets = {Package::Target::MslIos, Package::Target::Wgsl}};
    const Package package = compile(std::format(kSource, "", "@requires tileread feature=tiles\n"), options);

    ASSERT_EQ(package.programs.size(), 2U);
    EXPECT_EQ(package.programs[0].requirements, 0U);
    EXPECT_EQ(package.programs[0].targets.size(), 2U);
    EXPECT_EQ(package.programs[1].requirements, Package::requirementBit(Package::Requirement::TileRead));
    ASSERT_EQ(package.programs[1].targets.size(), 1U);
    EXPECT_EQ(package.programs[1].targets[0].target, Package::Target::MslIos);

    EXPECT_EQ(errors(std::format(kSource, "", ""), options), std::vector<std::string>{"shader.glsl:9:66: error: The fragment stage \"main_fs\" reads the tile input \"light\", which only some devices have. Add \"@requires tileread\" to the stage, with the feature of the variants that read it when the others do not."});
    EXPECT_EQ(errors(std::format(kSource, "@requires tileread\n", "@requires tileread feature=tiles\n"), options), std::vector<std::string>{"shader.glsl:3:11: error: The vertex stage \"main_vs\" requires \"tileread\", but only fragment stages read the colors of the pass."});
}

TEST_F(LanguageTest, ReportsTileInputsReadAtAnotherSample) {
    static constexpr std::string_view kSource = "@vs main_vs\nvoid main() {{\n    gl_Position = vec4(0.0);\n}}\n@end\n@fs main_fs\n@requires tileread\nlayout(input_attachment_index=0, binding=0) uniform subpassInputMS light;\nout vec4 frag_color;\nvoid main() {{\n    frag_color = subpassLoad(light, {});\n}}\n@end\n@program main main_vs main_fs\n";

    EXPECT_EQ(compile(std::format(kSource, "gl_SampleID")).programs.size(), 1U);
    EXPECT_EQ(errors(std::format(kSource, "gl_SampleID ^ 1")), std::vector<std::string>{"shader.glsl:6:1: error: The fragment stage \"main_fs\" reads a tile input at another sample than its own, which Metal cannot hand a stage. Read it with \"subpassLoad\" and \"gl_SampleID\" itself, such as \"subpassLoad(light, gl_SampleID)\"."});
}

TEST_F(LanguageTest, ReportsProgramsWhoseRequirementsNoTargetHas) {
    const std::string source = "@cs sum_cs\n@requires subgroups\nlayout(binding=0) buffer values_buffer { float values[]; };\nvoid main() {\n    values[gl_GlobalInvocationID.x] = subgroupAdd(1.0);\n}\n@end\n@program sum sum_cs\n";

    EXPECT_EQ(errors(source, {.targets = {Package::Target::Hlsl5, Package::Target::Glsl300es}}), std::vector<std::string>{"shader.glsl:8:1: error: The program \"sum\" runs on none of the targets that compile, since \"hlsl5\" has no subgroup functions and \"glsl300es\" has no compute stage. Compile it for another target too."});
    EXPECT_EQ(compile(source, {.targets = {Package::Target::Hlsl5, Package::Target::Spirv}}).programs[0].targets.size(), 1U);
}

// A requirement with a feature applies only to the variants that take the feature, so one source keeps the variants of one view, which every target runs, next to those of two views.
TEST_F(LanguageTest, VariantsTakeTheRequirementsOfTheirFeatures) {
    // clang-format off
    const Package package = compile(R"(@feature stereo HAYLEN_STEREO
@vs main_vs
@requires multiview feature=stereo
in vec2 corner;
flat out uint view;
void main() {
#ifdef HAYLEN_STEREO
    view = gl_ViewIndex;
#else
    view = 0u;
#endif
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
flat in uint view;
out vec4 frag_color;
void main() {
    frag_color = vec4(float(view));
}
@end
@program main main_vs main_fs
@variants main [stereo]
)");
    // clang-format on

    ASSERT_EQ(package.programs.size(), 2U);
    const Package::Program& single = package.programs[0];
    const Package::Program& stereo = package.programs[1];
    EXPECT_EQ(single.name, "main");
    EXPECT_EQ(single.requirements, 0U);
    EXPECT_EQ(single.targets.size(), Package::kTargets.size());
    EXPECT_EQ(stereo.name, "main_stereo");
    EXPECT_EQ(stereo.requirements, Package::requirementBit(Package::Requirement::Multiview));
    EXPECT_FALSE(std::ranges::any_of(stereo.targets, [](const Package::Code& code) { return code.target == Package::Target::Hlsl5 || code.target == Package::Target::Wgsl; }));
    EXPECT_EQ(stereo.targets.size(), Package::kTargets.size() - 2);
}

TEST_F(LanguageTest, ReportsRequirementsOfFeaturesThatDoNotExist) {
    const std::vector<std::string> found = errors(R"(@vs main_vs
@requires multiview feature=stereo
@requires multiview stereo
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
@program main main_vs main_fs
)");

    const std::vector<std::string> expected = {
        "shader.glsl:3:21: error: The tag \"@requires\" takes a requirement of the stage, such as \"@requires subgroups\", and the feature of the variants that it applies to when it does not apply to every variant, such as \"@requires multiview feature=stereo\".",
        "shader.glsl:2:21: error: The feature \"stereo\" is not declared. Declare it with \"@feature\", such as \"@feature stereo HAYLEN_STEREO\".",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, ReportsConstantsThatThePreprocessorTestsOrThatOtherNamesTake) {
    const std::vector<std::string> found = errors(R"(@feature lit HAYLEN_LIT
@constant fog HAYLEN_FOG
@constant haze HAYLEN_LIT
@constant mist
@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
out vec4 frag_color;
void main() {
#if defined(HAYLEN_FOG)
    frag_color = vec4(1.0);
#endif
}
@end
@program main main_vs main_fs
)");

    const std::vector<std::string> expected = {
        "shader.glsl:4:1: error: The tag \"@constant\" takes the name of a feature and the name of the boolean constant that the code reads, true in the variants that take the feature, such as \"@constant fog HAYLEN_FOG\".",
        "shader.glsl:13:13: error: The constant \"HAYLEN_FOG\" of the feature \"fog\" is a boolean that the code reads, which the preprocessor never sees. Test it with \"if (HAYLEN_FOG)\".",
        "shader.glsl:3:11: error: The constant \"HAYLEN_LIT\" of the feature \"haze\" takes a name that the feature \"lit\" already gives its variants.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, ReportsSwitchesThatAreVariantsOrThatOtherNamesTake) {
    const std::vector<std::string> found = errors(R"(@constant fog HAYLEN_FOG
@switch detail HAYLEN_DETAIL
@switch fog HAYLEN_THICK
@switch detail HAYLEN_FINE
@switch haze HAYLEN_FOG
@switch mist
@feature haze HAYLEN_HAZE
@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
out vec4 frag_color;
void main() {
#ifdef HAYLEN_DETAIL
    frag_color = vec4(1.0);
#endif
}
@end
@program main main_vs main_fs
@variants main [detail]
)");

    const std::vector<std::string> expected = {
        "shader.glsl:3:9: error: The feature \"fog\" is already declared at line 1 of \"shader.glsl\".", "shader.glsl:4:9: error: The switch \"detail\" is already declared at line 2 of \"shader.glsl\".", "shader.glsl:6:1: error: The tag \"@switch\" takes the name of a part of the code and the name of the boolean constant that guards it, false in the programs that leave the part out, such as \"@switch detail HAYLEN_DETAIL\".", "shader.glsl:7:10: error: The switch \"haze\" is already declared at line 5 of \"shader.glsl\".", "shader.glsl:1:11: error: The constant \"HAYLEN_FOG\" of the feature \"fog\" takes a name that the switch \"haze\" already takes.", "shader.glsl:16:8: error: The constant \"HAYLEN_DETAIL\" of the switch \"detail\" is a boolean that the code reads, which the preprocessor never sees. Test it with \"if (HAYLEN_DETAIL)\".", "shader.glsl:5:9: error: The constant \"HAYLEN_FOG\" of the switch \"haze\" takes a name that the feature \"fog\" already takes.", "shader.glsl:22:1: error: The name \"detail\" is a switch, which belongs to no variant. Declare it with \"@constant\" to give it variants, or leave it out here.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, TakesSixtyFourFeaturesAndSwitchesTogether) {
    std::string source = "@vs main_vs\nvoid main() {\n    gl_Position = vec4(0.0);\n}\n@end\n@fs main_fs\nout vec4 frag_color;\nvoid main() {\n    frag_color = vec4(1.0);\n}\n@end\n@program main main_vs main_fs\n";
    for (int place = 0; place < 32; ++place) {
        source += std::format("@feature feature{} HAYLEN_FEATURE{}\n@switch part{} HAYLEN_PART{}\n", place, place, place, place);
    }

    const Package package = compile(source);
    EXPECT_EQ(package.features.size(), 32U);
    EXPECT_EQ(package.switches.size(), 32U);
    EXPECT_EQ(errors(source + "@switch last HAYLEN_LAST\n"), std::vector<std::string>{"shader.glsl:77:9: error: A source declares at most 64 features and switches together."});
}

TEST_F(LanguageTest, ReportsStreamFramesThatAreNotDeclaredOrReadAsFrames) {
    const std::vector<std::string> found = errors(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
layout(binding = 2) uniform textureFrame first;
layout(binding = 3, chroma = 3, conversion = 9) uniform textureFrame second;
layout(binding = 4, chroma = 5, conversion = 0) uniform textureFrame second;
layout(binding = 0) uniform sampler frame_sampler;
out vec4 frag_color;
void main() {
    frag_color = texture(sampler2D(second, frame_sampler), vec2(0.0)) + haylen_sampleFrame(second, frame_sampler, vec2(0.0));
}
@end
@program main main_vs main_fs
)");

    // clang-format off
    const std::vector<std::string> expected = {
        "shader.glsl:7:29: error: A stream frame is declared on a line of its own with the slots of its texture, of the texture of its chroma and of its conversion block, such as \"layout(binding = 4, chroma = 5, conversion = 3) uniform textureFrame video;\".",
        "shader.glsl:8:70: error: The frame \"second\" binds its texture and the texture of its chroma to the same slot 3. Give the chroma a slot of its own.",
        "shader.glsl:8:70: error: The frame \"second\" binds its conversion block to 9, but uniform blocks bind from 0 to 7.",
        "shader.glsl:9:70: error: The fragment stage \"main_fs\" already declares the frame \"second\".",
        "shader.glsl:13:36: error: The frame \"second\" is read only through \"haylen_sampleFrame\", which takes it as its first argument, such as \"haylen_sampleFrame(second, second_sampler, uv)\".",
    };
    // clang-format on
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, ReportsVariantsWhoseRequirementsNoTargetHas) {
    const std::string source = "@feature stereo HAYLEN_STEREO\n@vs main_vs\n@requires multiview feature=stereo\nvoid main() {\n    gl_Position = vec4(0.0);\n}\n@end\n@fs main_fs\nout vec4 frag_color;\nvoid main() {\n    frag_color = vec4(1.0);\n}\n@end\n@program main main_vs main_fs\n@variants main [stereo]\n";

    EXPECT_EQ(errors(source, {.targets = {Package::Target::Hlsl5}}), std::vector<std::string>{"shader.glsl:14:1: error: The variant \"main_stereo\" of the program \"main\" runs on none of the targets that compile, since \"hlsl5\" has no view index of a pass of two views. Compile it for another target too."});
    EXPECT_EQ(compile(source, {.targets = {Package::Target::Hlsl5}, .without = {"stereo"}}).programs.size(), 1U);
}

TEST_F(LanguageTest, ComputeStagesWriteStorageBuffersWithoutTheDefineOfStorageBuffers) {
    const Package package = compile("@cs fill_cs\nlayout(binding=0) writeonly buffer values_buffer { vec4 values[]; };\nvoid main() {\n    values[gl_GlobalInvocationID.x] = vec4(1.0);\n}\n@end\n@program fill fill_cs\n");

    for (const Package::Code& code : package.programs[0].targets) {
        ASSERT_EQ(code.layout->storageBuffers.size(), 1U) << Package::targetName(code.target);
        EXPECT_EQ(code.layout->storageBuffers[0].access, Package::Access::Write);
    }
}

TEST_F(LanguageTest, ReportsProgramsDeclaredTwice) {
    const std::vector<std::string> found = errors(std::string(kStages) + "@program main main_vs main_fs\n@program main main_vs main_fs\n");

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:15:10: error: The program \"main\" is already declared at line 14 of \"shader.glsl\"."});
}

TEST_F(LanguageTest, ReportsFilesWithoutPrograms) {
    const std::vector<std::string> found = errors(kStages);

    EXPECT_EQ(found.size(), 1U);
    EXPECT_TRUE(found.front().ends_with("shader.glsl: error: The file declares no program. Declare one with \"@program\", such as \"@program sprite sprite_vs sprite_fs\"."));
}

TEST_F(LanguageTest, PastesBlocksAndTheBlocksTheyInclude) {
    const Package package = compile(R"(@block color
vec4 tint() {
    return vec4(scale(), 0.0, 0.0, 1.0);
}
@end

@block scale
float scale() {
    return 0.5;
}
@end

@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end

@fs main_fs
@include_block scale
@include_block color
out vec4 frag_color;
void main() {
    frag_color = tint();
}
@end

@program main main_vs main_fs
)");

    EXPECT_EQ(package.programs.size(), 1U);
}

TEST_F(LanguageTest, ReportsUnknownAndRecursiveBlocks) {
    const std::vector<std::string> found = errors(withProgram(R"(@block loop
@include_block loop
@end
@vs main_vs
@include_block missing
void main() {}
@end
@fs main_fs
@include_block loop
void main() {}
@end
)"));

    const std::vector<std::string> expected = {
        "shader.glsl:5:16: error: There is no block named \"missing\".",
        "shader.glsl:2:16: error: The block \"loop\" includes itself.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, IncludesNextToTheIncludingFileFirst) {
    write("lib/shared.glsl", "@include nested.glsl\n");
    write("lib/nested.glsl", "@block shared\nlayout(binding=1) uniform beside { vec4 value; };\n@end\n");
    write("first/lib/shared.glsl", "@block shared\nlayout(binding=1) uniform first { vec4 value; };\n@end\n");
    write("second/lib/shared.glsl", "@block shared\nlayout(binding=1) uniform second { vec4 value; };\n@end\n");
    const std::string source = withProgram(R"(@include lib/shared.glsl
@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@include_block shared
out vec4 frag_color;
void main() {
    frag_color = value;
}
@end
)");
    const Compiler::Options options{.includes = {folder.getPath() / "first", folder.getPath() / "second"}};

    EXPECT_EQ(compile(source, options).programs[0].targets.front().layout->blocks[0].name, "beside");

    std::filesystem::remove(folder.getPath() / "lib" / "shared.glsl");
    EXPECT_EQ(compile(source, options).programs[0].targets.front().layout->blocks[0].name, "first");
}

TEST_F(LanguageTest, IncludesEveryFileOnce) {
    write("a.glsl", "@block shared\nfloat shared_value() {\n    return 1.0;\n}\n@end\n");
    write("b.glsl", "@include a.glsl\n");
    const Package package = compile(withProgram(R"(@include a.glsl
@include b.glsl
@include shader.glsl
@vs main_vs
@include_block shared
void main() {
    gl_Position = vec4(shared_value());
}
@end
@fs main_fs
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
)"));

    EXPECT_EQ(package.programs.size(), 1U);
}

TEST_F(LanguageTest, ReportsMissingIncludes) {
    const std::vector<std::string> found = errors(withProgram(std::string("@include  lib/missing file.glsl\n") + std::string(kStages)));

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:1:11: error: The file \"lib/missing file.glsl\" is neither next to this file nor in an include folder."});
}

TEST_F(LanguageTest, MapsCompilerErrorsToTheFilesTheyComeFrom) {
    write("lib/common.glsl", "// Shared code.\n@block shared\nfloat twice(float value) {\n    return value * undefined_name;\n}\n@end\n");
    const std::vector<std::string> found = errors(withProgram(R"(@include lib/common.glsl

@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end

@fs main_fs
@include_block shared
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
)"));

    EXPECT_EQ(found, std::vector<std::string>{"lib/common.glsl:4:20: error: Undeclared identifier (\"undefined_name\")."});
}

TEST_F(LanguageTest, KeepsTheLinesOfTheStageAfterAPastedBlock) {
    write("lib/common.glsl", "@block shared\nfloat half_of(float value) {\n    return value * 0.5;\n}\n@end\n");
    const std::vector<std::string> found = errors(withProgram(R"(@include lib/common.glsl
@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@include_block shared
out vec4 frag_color;
void main() {
    frag_color = vec4(half_of(1.0));
    int count = 1.5;
}
@end
)"));

    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found.front(), "shader.glsl:12:9: error: Cannot convert from \"const float\" to \"temp highp int\" (\"=\").");
}

TEST_F(LanguageTest, ReportsTheErrorsOfBothStages) {
    const std::vector<std::string> found = errors(withProgram("@vs main_vs\nvoid main() {\n    float value = vertex_error;\n}\n@end\n@fs main_fs\nvoid main() {\n    float value = fragment_error;\n}\n@end\n"));

    const std::vector<std::string> expected = {
        "shader.glsl:3:19: error: Undeclared identifier (\"vertex_error\").",
        "shader.glsl:8:19: error: Undeclared identifier (\"fragment_error\").",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, CompilesVariantsWithTheDefinesOfTheirFeatures) {
    const std::string source = withProgram(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
layout(binding=0) uniform texture2D color_texture;
layout(binding=0) uniform sampler color_sampler;
#if defined(LIT) && defined(SHARP)
layout(binding=1) uniform texture2D normal_texture;
#endif
out vec4 frag_color;
void main() {
    frag_color = texture(sampler2D(color_texture, color_sampler), vec2(0.5));
}
@end
@feature lit LIT SHARP
@variants main [lit]
)");
    const Package package = compile(source);

    ASSERT_EQ(package.features.size(), 1U);
    EXPECT_EQ(package.features[0].defines, (std::vector<std::string>{"LIT", "SHARP"}));
    ASSERT_EQ(package.programs.size(), 2U);
    EXPECT_EQ(package.programs[0].name, "main");
    EXPECT_EQ(package.programs[0].targets.front().layout->textures.size(), 1U);
    EXPECT_EQ(package.programs[1].name, "main_lit");
    EXPECT_EQ(package.programs[1].key, 1U);
    EXPECT_EQ(package.programs[1].targets.front().layout->textures.size(), 2U);
}

// Variants that differ only in features that a stage never names share its code, while a stage that pastes words may name any constant, so its code follows every feature.
TEST_F(LanguageTest, SharesTheStagesWhoseCodeTheFeaturesOfAVariantLeaveAlone) {
    const Package package = compile(R"(@feature tinted TINTED
@constant lit LIT
@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs plain_fs
out vec4 frag_color;
void main() {
#ifdef TINTED
    frag_color = vec4(0.5);
#else
    frag_color = vec4(1.0);
#endif
}
@end
@fs pasted_fs
#define JOIN(first, second) first##second
out vec4 frag_color;
void main() {
    frag_color = vec4(JOIN(LI, T) ? 1.0 : 0.5);
}
@end
@program plain main_vs plain_fs
@program pasted main_vs pasted_fs
@variants plain [tinted] [lit]
@variants pasted [lit]
)",
                                    {.targets = {Package::Target::Glsl430}});

    ASSERT_EQ(package.programs.size(), 6U);
    const auto fragmentOf = [&package](std::size_t program) { return package.programs[program].targets.front().fragment.source; };
    EXPECT_EQ(fragmentOf(0), fragmentOf(1));
    EXPECT_EQ(fragmentOf(2), fragmentOf(3));
    EXPECT_NE(fragmentOf(0), fragmentOf(2));
    EXPECT_NE(fragmentOf(4), fragmentOf(5));
}

// Every target but "glsl300es" compiles with "HAYLEN_STORAGE_BUFFERS", so a stage reads its data from a storage buffer there and from a texture on the devices without storage buffers.
TEST_F(LanguageTest, CompilesTheTargetsWithoutStorageBuffersWithoutTheirDefine) {
    const Package package = compile(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
#ifdef HAYLEN_STORAGE_BUFFERS
layout(binding=0) readonly buffer values_buffer { vec4 values[]; };
#else
layout(binding=0) uniform texture2D values_texture;
layout(binding=0) uniform sampler values_sampler;
#endif
out vec4 frag_color;
void main() {
#ifdef HAYLEN_STORAGE_BUFFERS
    frag_color = values[2];
#else
    frag_color = texelFetch(sampler2D(values_texture, values_sampler), ivec2(2, 0), 0);
#endif
}
@end
@program main main_vs main_fs
)");

    ASSERT_EQ(package.programs.size(), 1U);
    for (const Package::Code& code : package.programs[0].targets) {
        const bool storage = code.target != Package::Target::Glsl300es;
        EXPECT_EQ(code.layout->storageBuffers.size(), storage ? 1U : 0U) << Package::targetName(code.target);
        EXPECT_EQ(code.layout->textures.size(), storage ? 0U : 1U) << Package::targetName(code.target);
        EXPECT_EQ(code.storageBuffers.size(), storage ? 1U : 0U) << Package::targetName(code.target);
    }
}

TEST_F(LanguageTest, ReportsStorageBuffersThatTheTargetsWithoutThemWouldRead) {
    const std::string source = R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
layout(binding=0) readonly buffer values_buffer { vec4 values[]; };
out vec4 frag_color;
void main() {
    frag_color = values[2];
}
@end
@program main main_vs main_fs
)";

    EXPECT_EQ(errors(source, {.targets = {Package::Target::Wgsl, Package::Target::Glsl300es}}), std::vector<std::string>{"shader.glsl:7:8: error: The fragment stage \"main_fs\" reads the storage buffer \"values_buffer\", which the target \"glsl300es\" has none of. Declare it and the code that reads it inside \"#ifdef HAYLEN_STORAGE_BUFFERS\", with other code for the targets without storage buffers."});
    EXPECT_EQ(compile(source, {.targets = {Package::Target::Wgsl, Package::Target::Glsl310es}}).programs[0].targets.size(), 2U);
}

TEST_F(LanguageTest, ExpandsTheGroupsOfVariantsIntoKeysAndNames) {
    const std::string source = std::string(kStages) + R"(@program main main_vs main_fs
@program other main_vs main_fs
@feature kind KIND
@feature uv UV
@feature maps MAPS UV
@feature lit LIT
@variants main [uv|maps] (lit)
@variants main kind
@variants * [lit]
)";
    const Package package = compile(source, {.targets = {Package::Target::Glsl430}});

    std::vector<std::pair<std::string, std::uint64_t>> programs;
    for (const Package::Program& program : package.programs) {
        programs.emplace_back(program.name, program.key);
    }
    const std::vector<std::pair<std::string, std::uint64_t>> expected = {{"main_lit", 0b1000}, {"main_uv_lit", 0b1010}, {"main_maps_lit", 0b1100}, {"main", 0b0001}, {"other", 0}, {"other_lit", 0b1000}};
    EXPECT_EQ(programs, expected);
    EXPECT_EQ(package.programs[3].program, "main");
    EXPECT_EQ(package.programs[5].program, "other");
}

// The variants that take a feature left out do not compile, the others keep their names and keys, and a feature that the source does not declare leaves out nothing.
TEST_F(LanguageTest, LeavesOutTheVariantsOfTheFeaturesThatTheOptionsLeaveOut) {
    const std::string source = std::string(kStages) + R"(@program main main_vs main_fs
@program other main_vs main_fs
@feature kind KIND
@feature uv UV
@feature maps MAPS UV
@feature lit LIT
@variants main [uv|maps] (lit)
@variants main kind
@variants * [lit]
)";
    const Package package = compile(source, {.targets = {Package::Target::Glsl430}, .without = {"maps", "shadows"}});

    std::vector<std::pair<std::string, std::uint64_t>> programs;
    for (const Package::Program& program : package.programs) {
        programs.emplace_back(program.name, program.key);
    }
    const std::vector<std::pair<std::string, std::uint64_t>> expected = {{"main_lit", 0b1000}, {"main_uv_lit", 0b1010}, {"main", 0b0001}, {"other", 0}, {"other_lit", 0b1000}};
    EXPECT_EQ(programs, expected);
}

TEST_F(LanguageTest, RejectsFeaturesLeftOutTwiceOrThatLeaveOutEveryVariant) {
    const std::string source = std::string(kStages) + "@program main main_vs main_fs\n@feature lit LIT\n@variants main lit\n";
    EXPECT_THROW(static_cast<void>(compile(source, {.without = {"lit", "lit"}})), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(compile(source, {.without = {"lit"}})), std::invalid_argument);
}

// A renderer reads the bits to tell a mesh whose colors or tangents a shader needs, and no variant takes, from one whose shader never looks at them. The library copies both into its structures, which counts for nothing.
TEST_F(LanguageTest, KeepsTheAttributesThatAShaderReadsWithoutAVariant) {
    write("mesh.glsl", R"(@feature uv HAYLEN_UV
@feature color HAYLEN_COLOR
@feature tangent HAYLEN_TANGENT
@attributes color tangent

@vs mesh_vs
in vec3 position;
out vec4 mesh_color;
out vec4 mesh_tangent;
#ifdef HAYLEN_COLOR
in vec4 color;
#endif
#ifdef HAYLEN_TANGENT
in vec4 tangent;
#endif
struct MeshVertex {
    vec3 position;
    vec4 color;
    vec4 tangent;
};
@include_block vertex_hook
void main() {
    MeshVertex v = MeshVertex(position, vec4(1.0), vec4(1.0));
#ifdef HAYLEN_COLOR
    v.color = color;
#endif
#ifdef HAYLEN_TANGENT
    v.tangent = tangent;
#endif
    move(v);
    mesh_color = v.color;
    mesh_tangent = v.tangent;
    gl_Position = vec4(v.position, 1.0);
}
@end

@fs mesh_fs
in vec4 mesh_color;
in vec4 mesh_tangent;
out vec4 frag_color;
struct MeshFragment {
    vec4 color;
    vec4 tangent;
};
@include_block fragment_hook
void main() {
    MeshFragment f;
    f.color = mesh_color;
    f.tangent = mesh_tangent;
    frag_color = paint(f);
}
@end

@program mesh mesh_vs mesh_fs
@variants * [uv] [color] [tangent]
)");
    write("tint.glsl", "@block tint\nvec4 tint(MeshFragment f) {\n    return f.color;\n}\n@end\n");

    struct Case {
        std::string_view move;
        std::string_view paint;
        std::string_view variants;
        std::vector<std::string> without;
        std::uint64_t taken = 0;
    };
    constexpr std::uint64_t kUv = 0b001;
    constexpr std::uint64_t kColor = 0b010;
    constexpr std::uint64_t kTangent = 0b100;
    const std::vector<Case> cases = {
        {"", "return vec4(1.0);", "@variants mesh [uv]", {}, kUv}, {"", "return f.color;", "@variants mesh [uv]", {}, kUv | kColor}, {"", "return tint(f);", "@variants mesh [uv]", {}, kUv | kColor}, {"", "return f.color;", "@variants mesh [uv] [color]", {"color"}, kUv | kColor}, {"v.position += v.tangent.xyz;", "return vec4(1.0);", "@variants mesh [uv]", {}, kUv | kTangent}, {"v.color = v.tangent;", "return vec4(1.0);", "@variants mesh [uv]", {}, kUv}, {"v.color += v.tangent;", "return f.color;", "@variants mesh [uv]", {}, kUv | kColor | kTangent}, {"", "#ifdef HAYLEN_UV\nreturn vec4(1.0);\n#else\nreturn f.color;\n#endif", "@variants mesh [uv]", {}, kUv | kColor}, {"", "return f.color + f.tangent;", "", {}, 0}, {"", "return f.color;", "", {"color", "tangent"}, kColor},
    };
    for (const Case& read : cases) {
        const std::string source = std::format("@include mesh.glsl\n@include tint.glsl\n@block vertex_hook\nvoid move(inout MeshVertex v) {{\n{}\n}}\n@end\n@block fragment_hook\n@include_block tint\nvec4 paint(MeshFragment f) {{\n{}\n}}\n@end\n{}\n", read.move, read.paint, read.variants);
        const Package package = compile(source, {.targets = {Package::Target::Glsl430}, .without = read.without});
        EXPECT_EQ(package.taken, read.taken) << source;
    }
}

TEST_F(LanguageTest, ReportsWrongAttributes) {
    const std::vector<std::string> found = errors(withProgram(std::string(kStages) + "@attributes\n@attributes color\n@attributes color\n"));

    const std::vector<std::string> expected = {
        "shader.glsl:14:1: error: The tag \"@attributes\" takes the features of the attributes that a mesh may lack, each with a vertex input of the name of the feature, such as \"@attributes color tangent\".",
        "shader.glsl:16:1: error: The attributes of the vertices are already named at line 15 of \"shader.glsl\".",
        "shader.glsl:15:13: error: The feature \"color\" is not declared. Declare it with \"@feature\", such as \"@feature color HAYLEN_COLOR\".",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, ReportsWrongFeaturesAndVariants) {
    const std::string source = std::string(kStages) + R"(@program main main_vs main_fs
@feature lit LIT
@feature lit SHARP
@feature 2d TWO
@feature bare
@variants main [glow]
@variants missing [lit]
@variants main [lit
@variants main [lit||lit]
)";
    const std::vector<std::string> expected = {
        "shader.glsl:16:10: error: The feature \"lit\" is already declared at line 15 of \"shader.glsl\".", "shader.glsl:17:10: error: The name \"2d\" is not an identifier. A name starts with a letter or an underscore and goes on with letters, digits and underscores.", "shader.glsl:18:1: error: The tag \"@feature\" takes the name of a feature and the defines it compiles with, such as \"@feature shadows HAYLEN_SHADOWS\".", "shader.glsl:21:16: error: The group has no \"]\" at its end.", "shader.glsl:22:21: error: A group has an empty alternative. Write the features of every alternative between the \"|\" of the group.", "shader.glsl:19:1: error: The feature \"glow\" is not declared. Declare it with \"@feature\", such as \"@feature glow HAYLEN_GLOW\".", "shader.glsl:20:1: error: There is no program named \"missing\" for these variants.",
    };
    EXPECT_EQ(errors(source), expected);
}

TEST_F(LanguageTest, ReportsVariantsThatTakeTheSameFeatures) {
    const std::string source = std::string(kStages) + R"(@program main main_vs main_fs
@feature lit LIT
@variants main [lit]
@variants main lit
)";
    const std::vector<std::string> expected = {"shader.glsl:17:1: error: The variant \"main\" takes the same features as a variant of the program \"main\" that the tag at line 16 of \"shader.glsl\" declares."};
    EXPECT_EQ(errors(source), expected);
}

TEST_F(LanguageTest, GivesEveryLineItsFileAndItsNumber) {
    write("where.glsl", "@block where\nconst int place = __LINE__;\n@end\n");
    const std::string numbered = std::string(kStages) + "@include where.glsl\n@cs numbered\n@include_block where\nlayout(local_size_x = 1) in;\nlayout(std430, binding = 0) buffer places {\n    int first;\n    int second;\n};\nvoid main() {\n    first = place;\n    second = __LINE__;\n}\n@end\n@program numbered numbered\n";
    const Package package = compile(numbered, {.targets = {Package::Target::Wgsl}});
    const std::string code = package.sources.at(static_cast<std::size_t>(package.programs.front().targets.front().compute.source)).code.read();
    EXPECT_NE(code.find("first = 2i;"), std::string::npos) << code;
    EXPECT_NE(code.find("second = 24i;"), std::string::npos) << code;

    const std::string directive = std::string(kStages) + "@cs main_cs\nlayout(local_size_x = 1) in;\n  # line 4\nvoid main() {}\n@end\n";
    EXPECT_EQ(errors(directive), std::vector<std::string>{"shader.glsl:16:3: error: The compiler gives every line of a stage its file and its number, so the source holds no \"#line\" directive. Remove it."});
}

TEST_F(LanguageTest, RejectsTargetsGivenTwice) {
    EXPECT_THROW(static_cast<void>(compile(withProgram(kStages), {.targets = {Package::Target::Wgsl, Package::Target::Wgsl}})), std::invalid_argument);
}

TEST_F(LanguageTest, SetsSampleAndSamplerTypes) {
    const Package package = compile(withProgram(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@sample_type depth_texture depth
@sampler_type plain_sampler nonfiltering
layout(binding=0) uniform texture2D color_texture;
layout(binding=1) uniform texture2D depth_texture;
layout(binding=2) uniform itexture2D index_texture;
layout(binding=3) uniform utexture3D mask_texture;
layout(binding=0) uniform sampler color_sampler;
layout(binding=1) uniform sampler plain_sampler;
layout(binding=2) uniform samplerShadow shadow_sampler;
out vec4 frag_color;
void main() {
    frag_color = texture(sampler2D(color_texture, color_sampler), vec2(0.5));
}
@end
)"));

    const Package::Layout& layout = *package.programs[0].targets.front().layout;
    ASSERT_EQ(layout.textures.size(), 4U);
    EXPECT_EQ(layout.textures[0].sampleType, Package::SampleType::Float);
    EXPECT_EQ(layout.textures[1].sampleType, Package::SampleType::Depth);
    EXPECT_EQ(layout.textures[2].sampleType, Package::SampleType::Sint);
    EXPECT_EQ(layout.textures[3].sampleType, Package::SampleType::Uint);
    ASSERT_EQ(layout.samplers.size(), 3U);
    EXPECT_EQ(layout.samplers[0].type, Package::SamplerType::Filtering);
    EXPECT_EQ(layout.samplers[1].type, Package::SamplerType::Nonfiltering);
    EXPECT_EQ(layout.samplers[2].type, Package::SamplerType::Comparison);
}

TEST_F(LanguageTest, TagsTravelWithTheirBlocks) {
    const Package package = compile(withProgram(R"(@block shadows
@sample_type shadow_texture unfilterable_float
layout(binding=4) uniform texture2D shadow_texture;
@end
@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@include_block shadows
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
)"));

    EXPECT_EQ(package.programs[0].targets.front().layout->textures.at(0).sampleType, Package::SampleType::UnfilterableFloat);
}

TEST_F(LanguageTest, ReportsTagsWithUnknownOrConflictingTypes) {
    const std::vector<std::string> found = errors(withProgram(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@sample_type color_texture filtered
@sampler_type color_sampler sharp
@sample_type depth_texture depth
@sample_type depth_texture unfilterable_float
layout(binding=0) uniform texture2D depth_texture;
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
)"));

    const std::vector<std::string> expected = {
        "shader.glsl:7:28: error: The sample type \"filtered\" is not \"float\", \"unfilterable_float\", \"depth\", \"sint\" or \"uint\".",
        "shader.glsl:8:29: error: The sampler type \"sharp\" is not \"filtering\", \"nonfiltering\" or \"comparison\".",
        "shader.glsl:10:14: error: The texture \"depth_texture\" already has the sample type \"depth\" at line 9 of \"shader.glsl\".",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, ReportsTypeTagsThatDoNotFitTheirDeclarations) {
    const std::vector<std::string> found = errors(withProgram(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@sample_type index_texture float
@sample_type color_texture sint
@sampler_type color_sampler comparison
@sampler_type shadow_sampler filtering
layout(binding=0) uniform texture2D color_texture;
layout(binding=1) uniform itexture2D index_texture;
layout(binding=0) uniform sampler color_sampler;
layout(binding=1) uniform samplerShadow shadow_sampler;
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
)"));

    const std::vector<std::string> expected = {
        "shader.glsl:7:14: error: The texture \"index_texture\" holds signed integers, so its sample type is \"sint\", not \"float\".",
        "shader.glsl:8:14: error: The texture \"color_texture\" holds floats, so its sample type is \"float\", \"unfilterable_float\" or \"depth\", not \"sint\".",
        "shader.glsl:9:15: error: The sampler \"color_sampler\" is a \"sampler\", so its type is \"filtering\" or \"nonfiltering\", not \"comparison\". Declare it as a \"samplerShadow\" to compare depths.",
        "shader.glsl:10:15: error: The sampler \"shadow_sampler\" is a \"samplerShadow\", so its type is \"comparison\", not \"filtering\".",
    };
    EXPECT_EQ(found, expected);
}

// The properties describe the members and textures of the source for the inspectors of materials, and a property in a block belongs to the stages that include it.
TEST_F(LanguageTest, DescribesTheMembersAndTexturesOfItsProperties) {
    // clang-format off
    const Package package = compile(withProgram(R"(@block material
@property tint color group="Rim light"
@property strength range=0,8.5 unit=lm
@property mode options="off,soft glow,hard"
@property albedo_texture group=Maps
layout(binding=1) uniform material_params {
    vec4 tint;
    float strength;
    int mode;
};
layout(binding=0) uniform texture2D albedo_texture;
layout(binding=0) uniform sampler albedo_sampler;
@end
@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@include_block material
out vec4 frag_color;
void main() {
    frag_color = texture(sampler2D(albedo_texture, albedo_sampler), vec2(0.5)) * tint * strength * float(mode);
}
@end
)"));
    // clang-format on

    ASSERT_EQ(package.properties.size(), 4U);
    EXPECT_EQ(package.properties[0], (Package::Property{.name = "tint", .color = true, .group = "Rim light"}));
    EXPECT_EQ(package.properties[1], (Package::Property{.name = "strength", .range = Package::Property::Range{.minimum = 0.0F, .maximum = 8.5F}, .unit = "lm"}));
    EXPECT_EQ(package.properties[2].name, "mode");
    EXPECT_EQ(package.properties[2].options, (std::vector<std::string>{"off", "soft glow", "hard"}));
    EXPECT_EQ(package.properties[3], (Package::Property{.name = "albedo_texture", .group = "Maps"}));
}

TEST_F(LanguageTest, ReportsPropertiesWithWrongAttributes) {
    // clang-format off
    const std::vector<std::string> found = errors(withProgram(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@property glow
@property glow shiny
@property glow color color
@property glow color=yes
@property glow unit
@property glow range=1,0
@property glow range=0,1 options=a,b
@property glow options=a,,b
@property glow group="Never closed
@property glow unit=m
@property glow unit=cm
layout(binding=0) uniform params {
    float glow;
};
out vec4 frag_color;
void main() {
    frag_color = vec4(glow);
}
@end
)"));
    // clang-format on

    const std::vector<std::string> expected = {
        "shader.glsl:7:11: error: The tag \"@property\" takes a member of a uniform block or a texture and its attributes, such as \"@property glow range=0,8 unit=m group=Glow\".", "shader.glsl:8:16: error: The attribute \"shiny\" does not exist. The attributes of \"@property\" are \"color\", \"range\", \"options\", \"unit\" and \"group\".", "shader.glsl:9:22: error: The attribute \"color\" is given twice.", "shader.glsl:10:16: error: The attribute \"color\" takes no value.", "shader.glsl:11:16: error: The attribute \"unit\" takes a value after \"=\", such as \"unit=m\".", "shader.glsl:12:16: error: The attribute \"range\" takes the smallest and the largest number separated by a comma, the smallest first, such as \"range=0,1\", not \"1,0\".", "shader.glsl:13:11: error: The property \"glow\" gives both a range and options, but an integer with options takes the places of its options as its values.", "shader.glsl:14:16: error: The attribute \"options\" takes the names of the options separated by commas, none of them empty, such as \"options=off,low,high\".", "shader.glsl:15:16: error: The value of the attribute \"group\" opens a double quote that the line never closes.", "shader.glsl:17:11: error: The property \"glow\" already has other attributes at line 16 of \"shader.glsl\".",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, ReportsPropertiesThatDoNotFitTheirDeclarations) {
    // clang-format off
    const std::vector<std::string> found = errors(withProgram(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@property glow color
@property level options=low,high
@property tint range=0,1
@property view unit=m
@property color_texture range=0,1
@property missing group=Lost
layout(binding=0) uniform params {
    float glow;
    float level;
    vec4 tint;
    mat4 view;
};
layout(binding=0) uniform texture2D color_texture;
layout(binding=0) uniform sampler color_sampler;
out vec4 frag_color;
void main() {
    frag_color = texture(sampler2D(color_texture, color_sampler), vec2(glow, level)) * tint * view[0];
}
@end
)"));
    // clang-format on

    const std::vector<std::string> expected = {
        "shader.glsl:7:16: error: The member \"glow\" is a \"float\", but a color is a \"vec3\" or a \"vec4\".", "shader.glsl:8:17: error: The member \"level\" is a \"float\", but options name the values of an \"int\".", "shader.glsl:10:16: error: The member \"view\" is a \"mat4\", but the attribute \"unit\" describes a number or a vector of numbers.", "shader.glsl:11:25: error: The texture \"color_texture\" takes only the attribute \"group\", but the attribute \"range\" describes the numbers of a member of a uniform block.", "shader.glsl:12:11: error: The fragment stage \"main_fs\" declares no member of a uniform block and no texture named \"missing\" in any variant.",
    };
    EXPECT_EQ(found, expected);
}

// A stage reads the samples of a multisampled texture one by one and never filters them, so its floats take no filtering or depth sample type.
TEST_F(LanguageTest, ReportsSampleTypesThatAMultisampledTextureCannotTake) {
    const std::vector<std::string> found = errors(withProgram(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@sample_type color_samples float
@sample_type depth_samples depth
layout(binding=0) uniform texture2DMS color_samples;
layout(binding=1) uniform texture2DMS depth_samples;
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
)"));

    const std::vector<std::string> expected = {
        "shader.glsl:7:14: error: The texture \"color_samples\" is multisampled, so a stage reads its samples without filtering and its sample type is \"unfilterable_float\", not \"float\".",
        "shader.glsl:8:14: error: The texture \"depth_samples\" is multisampled, so a stage reads its samples without filtering and its sample type is \"unfilterable_float\", not \"depth\".",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, KeepsTagsOfTexturesThatNoVariantCompiles) {
    const Package package = compile(R"(@feature soft HAYLEN_SOFT
@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
#ifdef HAYLEN_SOFT
@sample_type scene_depth depth
@sampler_type scene_sampler nonfiltering
layout(binding=0) uniform texture2D scene_depth;
layout(binding=0) uniform sampler scene_sampler;
#endif
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
@program main main_vs main_fs
)");

    ASSERT_EQ(package.programs.size(), 1U);
    EXPECT_TRUE(package.programs.front().targets.front().layout->textures.empty());
}

TEST_F(LanguageTest, ReportsTagsWhoseTextureOnlyACommentNames) {
    const std::vector<std::string> found = errors(withProgram(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@sample_type commented_depth depth
@sampler_type commented_sampler nonfiltering
// layout(binding=0) uniform texture2D commented_depth;
/* layout(binding=0) uniform sampler commented_sampler; */
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
)"));

    const std::vector<std::string> expected = {
        "shader.glsl:7:14: error: The fragment stage \"main_fs\" declares no texture named \"commented_depth\".",
        "shader.glsl:8:15: error: The fragment stage \"main_fs\" declares no sampler named \"commented_sampler\".",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(LanguageTest, ReportsTagsThatNameNothing) {
    const std::vector<std::string> found = errors(withProgram(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@sample_type missing_texture depth
@sampler_type missing_sampler nonfiltering
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
)"));

    const std::vector<std::string> expected = {
        "shader.glsl:7:14: error: The fragment stage \"main_fs\" declares no texture named \"missing_texture\".",
        "shader.glsl:8:15: error: The fragment stage \"main_fs\" declares no sampler named \"missing_sampler\".",
    };
    EXPECT_EQ(found, expected);
}

} // namespace haylen::shaderc::test
