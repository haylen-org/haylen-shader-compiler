#include <algorithm>
#include <cstdint>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "support/CompilerFixture.hpp"
#include "support/SpirvModule.hpp"
#include "support/TargetValidator.hpp"

namespace haylen::shaderc::test {

class TargetTest : public CompilerFixture {
  protected:
    using Bindings = std::map<int, Package::Binding>;

    // A program whose vertex stage hands its fragment stage one value of each type, which the fragment stage reads with the code of `reads`.
    [[nodiscard]] static std::string passing(const std::vector<std::string>& types, std::string_view reads = "") {
        std::string outputs;
        std::string writes;
        std::string inputs;
        std::string sums;
        for (std::size_t index = 0; index < types.size(); ++index) {
            const bool flat = types[index].starts_with("flat ");
            const std::string type = flat ? types[index].substr(5) : types[index];
            outputs += std::format("{}out {} value_{};\n", flat ? "flat " : "", type, index);
            writes += std::format("    value_{} = {}(1.0);\n", index, type);
            inputs += std::format("{}in {} value_{};\n", flat ? "flat " : "", type, index);
            sums += std::format("    sum += {};\n", type == "float" ? std::format("value_{}", index) : std::format("value_{}.x", index));
        }
        return std::format("@vs main_vs\nin vec2 corner;\n{}void main() {{\n{}    gl_Position = vec4(corner, 0.0, 1.0);\n}}\n@end\n@fs main_fs\n{}out vec4 frag_color;\nvoid main() {{\n    float sum = 0.0;\n{}{}    frag_color = vec4(sum);\n}}\n@end\n@program main main_vs main_fs\n", outputs, writes, inputs, sums, reads);
    }

    [[nodiscard]] static std::vector<std::string> repeat(std::string_view type, int count) {
        return std::vector<std::string>(static_cast<std::size_t>(count), std::string(type));
    }

    // A program with uniform blocks, textures and samplers in both stages at scattered slots, an integer block and vertex inputs.
    static constexpr std::string_view kSource = R"(@vs main_vs
layout(binding=2) uniform vertex_params {
    mat4 view_projection;
};
layout(binding=6) uniform texture2D height_texture;
layout(binding=3) uniform sampler height_sampler;
in vec2 corner;
in vec4 tint;
out vec4 color;
out vec2 uv;
void main() {
    float height = textureLod(sampler2D(height_texture, height_sampler), corner, 0.0).x;
    color = tint;
    uv = corner;
    gl_Position = view_projection * vec4(corner, height, 1.0);
}
@end

@fs main_fs
layout(binding=1) uniform fragment_params {
    vec4 fade;
    float strength;
};
layout(binding=5) uniform fragment_counts {
    ivec4 steps;
};
layout(binding=3) uniform texture2D color_texture;
layout(binding=9) uniform texture2D detail_texture;
layout(binding=1) uniform sampler color_sampler;
layout(binding=4) uniform sampler detail_sampler;
in vec4 color;
in vec2 uv;
out vec4 frag_color;
void main() {
    vec4 base = texture(sampler2D(color_texture, color_sampler), uv);
    vec4 detail = texture(sampler2D(detail_texture, detail_sampler), uv * float(steps.x));
    frag_color = base * detail * color * fade * strength;
}
@end

@program main main_vs main_fs
)";

    // A fragment stage that takes every derivative of GLSL, which the GLSL ES target cannot translate.
    static constexpr std::string_view kDerivativeSource = R"(@vs main_vs
in vec2 corner;
out vec2 uv;
void main() {
    uv = corner;
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
in vec2 uv;
out vec4 frag_color;
void main() {
    vec2 plain = dFdx(uv) + dFdy(uv) + fwidth(uv);
    vec2 fine = dFdxFine(uv) + dFdyFine(uv) + fwidthFine(uv);
    vec2 coarse = dFdxCoarse(uv) + dFdyCoarse(uv) + fwidthCoarse(uv);
    frag_color = vec4(plain + fine, coarse);
}
@end
@program main main_vs main_fs
)";

    // A program that samples cube array textures, with a sampler and with a sampler that compares depths, next to a program that samples none.
    static constexpr std::string_view kCubeArraySource = R"(@vs main_vs
in vec3 corner;
out vec3 direction;
void main() {
    direction = corner;
    gl_Position = vec4(corner, 1.0);
}
@end
@fs probe_fs
@sample_type shadow_texture depth
layout(binding=2) uniform textureCubeArray probe_texture;
layout(binding=5) uniform textureCubeArray shadow_texture;
layout(binding=1) uniform sampler probe_sampler;
layout(binding=3) uniform samplerShadow shadow_sampler;
in vec3 direction;
out vec4 frag_color;
void main() {
    vec4 probe = texture(samplerCubeArray(probe_texture, probe_sampler), vec4(direction, 2.0));
    float lit = texture(samplerCubeArrayShadow(shadow_texture, shadow_sampler), vec4(direction, 1.0), 0.5);
    frag_color = probe * lit;
}
@end
@fs plain_fs
in vec3 direction;
out vec4 frag_color;
void main() {
    frag_color = vec4(direction, 1.0);
}
@end
@program probe main_vs probe_fs
@program plain main_vs plain_fs
)";

    // A program that reads the samples of a multisampled texture one by one, with the sampler that the GLSL source combines it with, next to a program that reads none.
    static constexpr std::string_view kMultisampleSource = R"(@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs samples_fs
@sampler_type samples_sampler nonfiltering
layout(binding=0) uniform params {
    vec4 settings;
};
layout(binding=3) uniform texture2DMS view_samples;
layout(binding=2) uniform sampler samples_sampler;
out vec4 frag_color;
void main() {
    vec4 sum = vec4(0.0);
    for (int index = 0; index < int(settings.x); ++index) {
        sum += texelFetch(sampler2DMS(view_samples, samples_sampler), ivec2(gl_FragCoord.xy), index);
    }
    frag_color = sum / settings.x;
}
@end
@fs plain_fs
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
@program samples main_vs samples_fs
@program plain main_vs plain_fs
)";

    // A program that reads the texels of a depth texture one by one through a sampler that does not compare, next to a texture of floats of the same type that it samples.
    static constexpr std::string_view kDepthFetchSource = R"(@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs depth_fs
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform texture2D depth_image;
layout(binding=1) uniform texture2D color_image;
layout(binding=0) uniform sampler depth_sampler;
layout(binding=1) uniform sampler color_sampler;
out vec4 frag_color;
void main() {
    float depth = texelFetch(sampler2D(depth_image, depth_sampler), ivec2(gl_FragCoord.xy), 0).r;
    frag_color = texture(sampler2D(color_image, color_sampler), gl_FragCoord.xy) * depth;
}
@end
@program depth main_vs depth_fs
)";

    // A program that reads storage buffers in both stages next to a uniform block, with a texture in their place for the targets without storage buffers.
    static constexpr std::string_view kStorageSource = R"(@vs main_vs
layout(binding=1) uniform vertex_params {
    mat4 view_projection;
};
#ifdef HAYLEN_STORAGE_BUFFERS
layout(binding=3) readonly buffer instances {
    vec4 offsets[];
};
#endif
in vec2 corner;
in uint instance;
flat out uint light;
void main() {
    vec4 offset = vec4(0.0);
#ifdef HAYLEN_STORAGE_BUFFERS
    offset = offsets[instance];
#endif
    light = instance;
    gl_Position = view_projection * vec4(corner + offset.xy, 0.0, 1.0);
}
@end
@fs main_fs
#ifdef HAYLEN_STORAGE_BUFFERS
layout(binding=0) readonly buffer lights {
    uvec4 header;
    vec4 colors[];
};
#else
layout(binding=2) uniform texture2D light_texture;
layout(binding=0) uniform sampler light_sampler;
#endif
flat in uint light;
out vec4 frag_color;
void main() {
#ifdef HAYLEN_STORAGE_BUFFERS
    frag_color = colors[light + header.x];
#else
    frag_color = texelFetch(sampler2D(light_texture, light_sampler), ivec2(int(light), 0), 0);
#endif
}
@end
@program main main_vs main_fs
)";

    // Counts the matches of a pattern in a source.
    static std::ptrdiff_t count(const std::string& text, const std::string& pattern) {
        const std::regex expression(pattern);
        return std::distance(std::sregex_iterator(text.begin(), text.end(), expression), std::sregex_iterator());
    }

    // The bindings of the targets with descriptor sets, SPIR-V and WGSL.
    static inline const Bindings kSetBlocks = {{1, {.set = 0, .binding = 1}}, {2, {.set = 0, .binding = 2}}, {5, {.set = 0, .binding = 5}}};
    static inline const Bindings kSetTextures = {{3, {.set = 1, .binding = 3}}, {6, {.set = 1, .binding = 6}}, {9, {.set = 1, .binding = 9}}};
    static inline const Bindings kSetSamplers = {{1, {.set = 1, .binding = 65}}, {3, {.set = 1, .binding = 67}}, {4, {.set = 1, .binding = 68}}};

    static const Package::Code& codeFor(const Package& package, Package::Target target) {
        return *std::ranges::find(package.programs[0].targets, target, &Package::Code::target);
    }

    static const std::string& vertexOf(const Package& package, Package::Target target) {
        return package.sources[static_cast<std::size_t>(codeFor(package, target).vertex.source)].code;
    }

    static const std::string& fragmentOf(const Package& package, Package::Target target) {
        return package.sources[static_cast<std::size_t>(codeFor(package, target).fragment.source)].code;
    }

    static const std::string& sourceOf(const Package& package, const Package::Function& function) {
        return package.sources[static_cast<std::size_t>(function.source)].code;
    }

    static bool contains(const std::string& text, std::string_view part) {
        return text.find(part) != std::string::npos;
    }
};

TEST_F(TargetTest, CompilesTheRequestedTargetsInTheirOwnOrder) {
    const Package package = compile(kSource, {.targets = {Package::Target::Wgsl, Package::Target::MslIos}});

    ASSERT_EQ(package.programs[0].targets.size(), 2U);
    EXPECT_EQ(package.programs[0].targets[0].target, Package::Target::MslIos);
    EXPECT_EQ(package.programs[0].targets[1].target, Package::Target::Wgsl);
}

TEST_F(TargetTest, MetalNumbersTheResourcesOfEachStageFromZero) {
    const Package package = compile(kSource);

    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
        const Package::Code& code = codeFor(package, target);
        EXPECT_EQ(code.blocks, (Bindings{{1, {.binding = 0}}, {2, {.binding = 0}}, {5, {.binding = 1}}}));
        EXPECT_EQ(code.textures, (Bindings{{3, {.binding = 0}}, {6, {.binding = 0}}, {9, {.binding = 1}}}));
        EXPECT_EQ(code.samplers, (Bindings{{1, {.binding = 0}}, {3, {.binding = 0}}, {4, {.binding = 1}}}));
        EXPECT_EQ(code.vertex.entry, "main0");
        EXPECT_EQ(code.fragment.entry, "main0");
    }

    const std::string& vertex = vertexOf(package, Package::Target::MslMacos);
    const std::string& fragment = fragmentOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(vertex, "[[stage_in]]")) << vertex;
    EXPECT_TRUE(contains(vertex, "float2 corner [[attribute(0)]];")) << vertex;
    EXPECT_TRUE(contains(vertex, "float4 tint [[attribute(1)]];")) << vertex;
    EXPECT_TRUE(contains(vertex, "[[buffer(0)]]")) << vertex;
    EXPECT_TRUE(contains(vertex, "[[texture(0)]]")) << vertex;
    EXPECT_TRUE(contains(vertex, "[[sampler(0)]]")) << vertex;
    EXPECT_TRUE(contains(vertex, "vertex main0_out main0(")) << vertex;
    EXPECT_TRUE(contains(fragment, "[[buffer(0)]]")) << fragment;
    EXPECT_TRUE(contains(fragment, "[[buffer(1)]]")) << fragment;
    EXPECT_TRUE(contains(fragment, "[[texture(0)]]")) << fragment;
    EXPECT_TRUE(contains(fragment, "[[texture(1)]]")) << fragment;
    EXPECT_TRUE(contains(fragment, "[[sampler(0)]]")) << fragment;
    EXPECT_TRUE(contains(fragment, "[[sampler(1)]]")) << fragment;
    EXPECT_TRUE(contains(fragment, "fragment main0_out main0(")) << fragment;
}

TEST_F(TargetTest, IosTargetsShareTheirSources) {
    const Package package = compile(kSource);

    EXPECT_EQ(codeFor(package, Package::Target::MslIos).vertex.source, codeFor(package, Package::Target::MslIosSimulator).vertex.source);
    EXPECT_EQ(codeFor(package, Package::Target::MslIos).fragment.source, codeFor(package, Package::Target::MslIosSimulator).fragment.source);
}

TEST_F(TargetTest, HlslUsesTheRegistersOfEachStageAndTexcoordSemantics) {
    const Package package = compile(kSource);

    const Package::Code& code = codeFor(package, Package::Target::Hlsl5);
    EXPECT_EQ(code.blocks, (Bindings{{1, {.binding = 0}}, {2, {.binding = 0}}, {5, {.binding = 1}}}));
    EXPECT_EQ(code.textures, (Bindings{{3, {.binding = 3}}, {6, {.binding = 6}}, {9, {.binding = 9}}}));
    EXPECT_EQ(code.samplers, (Bindings{{1, {.binding = 1}}, {3, {.binding = 3}}, {4, {.binding = 4}}}));
    EXPECT_EQ(code.vertex.entry, "main");
    EXPECT_EQ(code.vertex.profile, "vs_5_0");
    EXPECT_EQ(code.fragment.profile, "ps_5_0");

    const std::string& vertex = vertexOf(package, Package::Target::Hlsl5);
    const std::string& fragment = fragmentOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(vertex, "float2 corner : TEXCOORD0;")) << vertex;
    EXPECT_TRUE(contains(vertex, "float4 tint : TEXCOORD1;")) << vertex;
    EXPECT_TRUE(contains(vertex, "register(b0)")) << vertex;
    EXPECT_TRUE(contains(vertex, "register(t6)")) << vertex;
    EXPECT_TRUE(contains(vertex, "register(s3)")) << vertex;
    EXPECT_TRUE(contains(fragment, "register(b0)")) << fragment;
    EXPECT_TRUE(contains(fragment, "register(b1)")) << fragment;
    EXPECT_TRUE(contains(fragment, "register(t9)")) << fragment;
    EXPECT_TRUE(contains(fragment, "register(s4)")) << fragment;
}

TEST_F(TargetTest, GlslKeepsBlocksOfTheStd140LayoutThatBindByName) {
    const Package package = compile(kSource);

    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        const Package::Code& code = codeFor(package, target);
        EXPECT_EQ(code.blockNames, (std::map<int, std::string>{{1, "fragment_params"}, {2, "vertex_params"}, {5, "fragment_counts"}}));
        EXPECT_TRUE(code.blocks.empty());
        EXPECT_TRUE(code.textures.empty());
        EXPECT_EQ(code.vertex.entry, "main");
        EXPECT_TRUE(contains(vertexOf(package, target), "uniform vertex_params")) << vertexOf(package, target);
        EXPECT_TRUE(contains(vertexOf(package, target), "std140")) << vertexOf(package, target);
        EXPECT_FALSE(contains(vertexOf(package, target), "binding")) << vertexOf(package, target);
        EXPECT_TRUE(contains(fragmentOf(package, target), "uniform fragment_params")) << fragmentOf(package, target);
        EXPECT_TRUE(contains(fragmentOf(package, target), "uniform fragment_counts")) << fragmentOf(package, target);
    }
}

TEST_F(TargetTest, GlslCombinesTexturesAndSamplersByName) {
    const Package package = compile(kSource);

    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_TRUE(contains(vertexOf(package, target), "sampler2D height_texture_height_sampler;")) << vertexOf(package, target);
        EXPECT_TRUE(contains(fragmentOf(package, target), "sampler2D color_texture_color_sampler;"));
        EXPECT_TRUE(contains(fragmentOf(package, target), "sampler2D detail_texture_detail_sampler;"));
        EXPECT_FALSE(contains(fragmentOf(package, target), "binding"));
    }
}

TEST_F(TargetTest, GlslKeepsTheNamesOfVertexInputs) {
    const Package package = compile(kSource);

    EXPECT_TRUE(contains(vertexOf(package, Package::Target::Glsl430), "layout(location = 0) in vec2 corner;"));
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::Glsl300es), "layout(location = 1) in vec4 tint;"));
}

// Every target keeps the depth of clip space that the source writes, so a GPU device of OpenGL loses none of its precision to a conversion in the shader.
TEST_F(TargetTest, GlslKeepsTheDepthOfClipSpaceOfTheSource) {
    const Package package = compile(kSource);

    EXPECT_TRUE(contains(vertexOf(package, Package::Target::Glsl430), "#version 430"));
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::Glsl300es), "#version 300 es"));
    EXPECT_TRUE(contains(fragmentOf(package, Package::Target::Glsl300es), "precision highp float;"));
    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_FALSE(contains(vertexOf(package, target), "gl_Position.z")) << vertexOf(package, target);
    }
}

TEST_F(TargetTest, GlslKeepsBlocksThatMixFloatsAndIntegers) {
    const std::string source = R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
layout(binding=0) uniform mixed {
    vec4 tint;
    int steps;
};
out vec4 frag_color;
void main() {
    frag_color = tint * float(steps);
}
@end
@program main main_vs main_fs
)";

    const Package package = compile(source, {.targets = {Package::Target::Glsl430, Package::Target::Glsl300es}});
    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_TRUE(contains(fragmentOf(package, target), "int steps;")) << fragmentOf(package, target);
        EXPECT_TRUE(contains(fragmentOf(package, target), "vec4 tint;")) << fragmentOf(package, target);
    }
}

TEST_F(TargetTest, WgslBindsBlocksInGroupZeroAndResourcesInGroupOne) {
    const Package package = compile(kSource);

    const Package::Code& code = codeFor(package, Package::Target::Wgsl);
    EXPECT_EQ(code.blocks, kSetBlocks);
    EXPECT_EQ(code.textures, kSetTextures);
    EXPECT_EQ(code.samplers, kSetSamplers);
    EXPECT_EQ(code.vertex.entry, "main");
    EXPECT_EQ(code.fragment.entry, "main");

    const std::string& vertex = vertexOf(package, Package::Target::Wgsl);
    const std::string& fragment = fragmentOf(package, Package::Target::Wgsl);
    EXPECT_TRUE(contains(vertex, "@group(0u) @binding(2u)")) << vertex;
    EXPECT_TRUE(contains(vertex, "@group(1u) @binding(6u)")) << vertex;
    EXPECT_TRUE(contains(vertex, "@group(1u) @binding(67u)")) << vertex;
    EXPECT_TRUE(contains(vertex, "@vertex")) << vertex;
    EXPECT_TRUE(contains(fragment, "@group(0u) @binding(1u)")) << fragment;
    EXPECT_TRUE(contains(fragment, "@group(0u) @binding(5u)")) << fragment;
    EXPECT_TRUE(contains(fragment, "@group(1u) @binding(9u)")) << fragment;
    EXPECT_TRUE(contains(fragment, "@group(1u) @binding(68u)")) << fragment;
    EXPECT_TRUE(contains(fragment, "@fragment")) << fragment;
}

TEST_F(TargetTest, HlslTakesFineDerivativesExceptTheCoarseForms) {

    const Package package = compile(kDerivativeSource, {.targets = {Package::Target::Hlsl5}});

    // Direct3D computes its plain derivatives coarsely, while the other graphics APIs compute them for every pixel.
    const std::string& fragment = fragmentOf(package, Package::Target::Hlsl5);
    EXPECT_EQ(count(fragment, R"(\bddx\()"), 0) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddy\()"), 0) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddx_fine\()"), 4) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddy_fine\()"), 4) << fragment;
    EXPECT_EQ(count(fragment, R"(\babs\(ddx_fine\()"), 2) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddx_coarse\()"), 1) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddy_coarse\()"), 1) << fragment;
    EXPECT_EQ(count(fragment, R"(\bfwidth\()"), 1) << fragment;
}

TEST_F(TargetTest, WgslTakesFineDerivativesExceptTheCoarseForms) {
    const Package package = compile(kDerivativeSource, {.targets = {Package::Target::Wgsl}});

    // WebGPU may compute its plain derivatives coarsely, while the other graphics APIs compute them for every pixel.
    const std::string& fragment = fragmentOf(package, Package::Target::Wgsl);
    EXPECT_EQ(count(fragment, R"(\b(dpdx|dpdy|fwidth)\()"), 0) << fragment;
    EXPECT_EQ(count(fragment, R"(\bdpdxFine\()"), 2) << fragment;
    EXPECT_EQ(count(fragment, R"(\bdpdyFine\()"), 2) << fragment;
    EXPECT_EQ(count(fragment, R"(\bfwidthFine\()"), 2) << fragment;
    EXPECT_EQ(count(fragment, R"(\bdpdxCoarse\()"), 1) << fragment;
    EXPECT_EQ(count(fragment, R"(\bdpdyCoarse\()"), 1) << fragment;
    EXPECT_EQ(count(fragment, R"(\bfwidthCoarse\()"), 1) << fragment;
    EXPECT_EQ(TargetValidator::validateWgsl(fragment), "");
}

TEST_F(TargetTest, VertexStagesPassOnlyTheOutputsThatTheFragmentStageDeclares) {
    const std::string source = R"(@vs main_vs
in vec2 corner;
out vec4 first;
out vec4 second;
out vec4 third;
void main() {
    first = vec4(1.0);
    second = vec4(2.0);
    third = vec4(3.0);
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
in vec4 first;
in vec4 third;
out vec4 frag_color;
void main() {
    frag_color = first + third;
}
@end
@program main main_vs main_fs
)";

    const Package package = compile(source);

    // Direct3D links the stages by the order of their variables, so both stages of HLSL list the same semantics.
    const std::string& vertex = vertexOf(package, Package::Target::Hlsl5);
    const std::string& fragment = fragmentOf(package, Package::Target::Hlsl5);
    for (const std::string& text : {vertex, fragment}) {
        EXPECT_TRUE(contains(text, "float4 first : TEXCOORD0;")) << text;
        EXPECT_TRUE(contains(text, "float4 third : TEXCOORD2;")) << text;
        EXPECT_FALSE(contains(text, "TEXCOORD1")) << text;
    }
    EXPECT_FALSE(contains(vertexOf(package, Package::Target::MslMacos), "[[user(locn1)]]"));
    EXPECT_FALSE(contains(vertexOf(package, Package::Target::Glsl430), "out vec4 second;"));
    EXPECT_EQ(TargetValidator::validateGlsl(vertexOf(package, Package::Target::Glsl300es), fragmentOf(package, Package::Target::Glsl300es)), "");
    EXPECT_EQ(TargetValidator::validateWgsl(vertexOf(package, Package::Target::Wgsl)), "");
    EXPECT_EQ(TargetValidator::validateSpirv(vertexOf(package, Package::Target::Spirv)), "");
}

// OpenGL ES 3.0 and WebGL2 guarantee a fragment stage 15 rows of 4 components for its inputs, and the special inputs that it reads, such as "gl_FragCoord", take their rows too, while the other targets compile the same program.
TEST_F(TargetTest, GlslEsFailsAProgramWhoseFragmentInputsPassTheRowsThatOpenGlEsGuarantees) {
    const Compiler::Options glslEs{.targets = {Package::Target::Glsl300es}};
    EXPECT_EQ(compile(passing(repeat("vec4", 15)), glslEs).programs.size(), 1U);
    EXPECT_EQ(compile(passing(repeat("vec4", 15), "    sum += gl_FragCoord.x;\n"), {.targets = {Package::Target::Glsl430, Package::Target::Spirv}}).programs.size(), 1U);

    const std::vector<std::string> found = errors(passing(repeat("vec4", 15), "    sum += gl_FragCoord.x;\n"), glslEs);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_NE(found[0].find("The program \"main\" passes values from its vertex stage \"main_vs\" to its fragment stage \"main_fs\" that take 16 rows of 4 components"), std::string::npos) << found[0];
    EXPECT_NE(found[0].find("OpenGL ES 3.0 and WebGL2 guarantee a fragment stage 15 rows"), std::string::npos) << found[0];
}

// The rows count as GLSL ES 3.00 packs the inputs: scalars fill the free columns of the rows of vectors, while a row holds flat or smooth values but not both, so 15 vec3 and 15 floats take 15 rows and 15 vec3 and one flat float take 16.
TEST_F(TargetTest, GlslEsCountsTheInputsAsGlslEsPacksThem) {
    const Compiler::Options glslEs{.targets = {Package::Target::Glsl300es}};
    std::vector<std::string> packed = repeat("vec3", 15);
    std::ranges::copy(repeat("float", 15), std::back_inserter(packed));
    EXPECT_EQ(compile(passing(packed), glslEs).programs.size(), 1U);

    std::vector<std::string> mixed = repeat("vec3", 15);
    mixed.emplace_back("flat float");
    const std::vector<std::string> found = errors(passing(mixed), glslEs);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_NE(found[0].find("take 16 rows"), std::string::npos) << found[0];
}

// A fragment stage that reads "gl_FrontFacing" counts the face and the turn of clip space that the OpenGL devices of Haylen hand it, two flat scalars that share one row.
TEST_F(TargetTest, GlslEsCountsTheFaceAndTheTurnOfClipSpace) {
    const Compiler::Options glslEs{.targets = {Package::Target::Glsl300es}};
    constexpr std::string_view kFace = "    sum += gl_FrontFacing ? 1.0 : 0.0;\n";
    EXPECT_EQ(compile(passing(repeat("vec4", 14), kFace), glslEs).programs.size(), 1U);

    const std::vector<std::string> found = errors(passing(repeat("vec4", 15), kFace), glslEs);
    ASSERT_EQ(found.size(), 1U);
    EXPECT_NE(found[0].find("take 16 rows"), std::string::npos) << found[0];
}

TEST_F(TargetTest, EveryTargetCompilesAVertexStageThatWritesThePointSize) {
    const std::string source = R"(@vs main_vs
in vec2 corner;
void main() {
    gl_PointSize = 1.0;
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
@program main main_vs main_fs
)";

    const Package package = compile(source);

    EXPECT_TRUE(contains(vertexOf(package, Package::Target::MslMacos), "[[point_size]]"));
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::Glsl300es), "gl_PointSize = 1.0;"));
    EXPECT_FALSE(contains(vertexOf(package, Package::Target::Hlsl5), "PSIZE"));
    EXPECT_EQ(TargetValidator::validateWgsl(vertexOf(package, Package::Target::Wgsl)), "");
    EXPECT_EQ(TargetValidator::validateSpirv(vertexOf(package, Package::Target::Spirv)), "");
}

TEST_F(TargetTest, EverySourceDefinesItsEntryPoints) {
    const Package package = compile(kSource);

    for (const Package::Code& code : package.programs[0].targets) {
        for (const Package::Function* function : {&code.vertex, &code.fragment}) {
            const std::string& source = package.sources[static_cast<std::size_t>(function->source)].code;
            const std::string text = code.target == Package::Target::Spirv ? SpirvModule::disassemble(source).value_or("") : source;
            const std::string entry = code.target == Package::Target::Spirv ? std::format("\"{}\"", function->entry) : function->entry + "(";
            EXPECT_TRUE(contains(text, entry)) << Package::targetName(code.target);
        }
    }
}

TEST_F(TargetTest, GlslSourcesPassGlslang) {
    const Package package = compile(kSource);

    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_EQ(TargetValidator::validateGlsl(vertexOf(package, target), fragmentOf(package, target)), "") << Package::targetName(target);
    }
}

TEST_F(TargetTest, WgslSourcesPassTint) {
    const Package package = compile(kSource);

    EXPECT_EQ(TargetValidator::validateWgsl(vertexOf(package, Package::Target::Wgsl)), "");
    EXPECT_EQ(TargetValidator::validateWgsl(fragmentOf(package, Package::Target::Wgsl)), "");
}

TEST_F(TargetTest, MetalSourcesPassTheMetalCompilerWhenItIsInstalled) {
    if (!TargetValidator::canValidateMetal()) {
        GTEST_SKIP() << "The Metal toolchain of Xcode is not installed, so the Metal sources are not compiled.";
    }
    const Package package = compile(kSource);

    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
        EXPECT_EQ(TargetValidator::validateMetal({vertexOf(package, target), fragmentOf(package, target)}, target), "") << Package::targetName(target);
    }
}

TEST_F(TargetTest, HlslSourcesPassFxcWhenItIsInstalled) {
    if (!TargetValidator::canValidateHlsl()) {
        GTEST_SKIP() << "The HLSL compiler \"fxc\" is not on the path, so the HLSL sources are not compiled.";
    }
    const Package package = compile(kSource);

    const Package::Code& code = codeFor(package, Package::Target::Hlsl5);
    for (const Package::Function* function : {&code.vertex, &code.fragment}) {
        EXPECT_EQ(TargetValidator::validateHlsl(package.sources[static_cast<std::size_t>(function->source)].code, function->profile, function->entry), "") << function->profile;
    }
}

TEST_F(TargetTest, SpirvBindsBlocksInSetZeroAndResourcesInSetOne) {
    const Package package = compile(kSource);

    const Package::Code& code = codeFor(package, Package::Target::Spirv);
    EXPECT_EQ(code.blocks, kSetBlocks);
    EXPECT_EQ(code.textures, kSetTextures);
    EXPECT_EQ(code.samplers, kSetSamplers);
    EXPECT_EQ(code.vertex.entry, "main");
    EXPECT_EQ(code.fragment.entry, "main");

    const std::optional<std::string> vertex = SpirvModule::disassemble(vertexOf(package, Package::Target::Spirv));
    const std::optional<std::string> fragment = SpirvModule::disassemble(fragmentOf(package, Package::Target::Spirv));
    ASSERT_TRUE(vertex && fragment);
    for (const std::string_view part : {"OpEntryPoint Vertex %main \"main\"", "OpDecorate %_ DescriptorSet 0", "OpDecorate %_ Binding 2", "OpDecorate %height_texture DescriptorSet 1", "OpDecorate %height_texture Binding 6", "OpDecorate %height_sampler DescriptorSet 1", "OpDecorate %height_sampler Binding 67"}) {
        EXPECT_TRUE(contains(*vertex, part)) << part << "\n" << *vertex;
    }
    for (const std::string_view part : {"OpEntryPoint Fragment %main \"main\"", "OpDecorate %detail_texture Binding 9", "OpDecorate %color_sampler Binding 65", "OpDecorate %detail_sampler Binding 68"}) {
        EXPECT_TRUE(contains(*fragment, part)) << part << "\n" << *fragment;
    }
}

TEST_F(TargetTest, SpirvKeepsTheLocationsOfVertexInputsAndTheClipSpace) {
    const Package package = compile(kSource);

    const std::optional<std::string> vertex = SpirvModule::disassemble(vertexOf(package, Package::Target::Spirv));
    ASSERT_TRUE(vertex);
    EXPECT_TRUE(contains(*vertex, "OpDecorate %corner Location 0")) << *vertex;
    EXPECT_TRUE(contains(*vertex, "OpDecorate %tint Location 1")) << *vertex;
    EXPECT_FALSE(contains(*vertex, "OpFNegate")) << *vertex;
}

TEST_F(TargetTest, SpirvWritesModulesAsLittleEndianWords) {
    const Package package = compile(kSource, {.targets = {Package::Target::Spirv}});

    const std::string& bytes = vertexOf(package, Package::Target::Spirv);
    EXPECT_EQ(bytes.size() % 4, 0U);
    EXPECT_TRUE(bytes.starts_with("\x03\x02\x23\x07")) << bytes.size();
    const std::optional<std::vector<std::uint32_t>> words = SpirvModule::decode(bytes);
    ASSERT_TRUE(words);
    ASSERT_GE(words->size(), 5U);
    EXPECT_EQ((*words)[0], 0x07230203U);
    EXPECT_EQ((*words)[1], 0x00010000U);
}

TEST_F(TargetTest, CompilesMetalLibrariesThatGoWithTheirSourcesWhenTheToolchainIsInstalled) {
    if (!TargetValidator::canValidateMetal()) {
        GTEST_SKIP() << "The Metal toolchain of Xcode is not installed, so no Metal library compiles.";
    }
    const Compiler::Options options{.targets = {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::Wgsl}, .metalLibraries = {{.target = Package::Target::MslMacos, .sdk = "macosx", .triple = "air64-apple-macos12.0"}, {.target = Package::Target::MslIos, .sdk = "iphoneos", .triple = "air64-apple-ios15.0"}}};
    const Package package = compile(kSource, options);

    for (const Package::Source& source : package.sources) {
        const bool metal = source.target != Package::Target::Wgsl;
        EXPECT_EQ(source.library.empty(), !metal) << Package::targetName(source.target);
        if (metal) {
            EXPECT_TRUE(std::string(source.library.begin(), source.library.begin() + 4) == "MTLB") << Package::targetName(source.target);
        }
    }
    // The macOS and iOS code is the same text, which keeps a source and a library for each target.
    EXPECT_NE(codeFor(package, Package::Target::MslMacos).vertex.source, codeFor(package, Package::Target::MslIos).vertex.source);
    EXPECT_EQ(compile(kSource, options).sources[0].library, package.sources[0].library);
}

TEST_F(TargetTest, WritesThePortTargetThroughTheShaderToolOfAPort) {
    const Package package = compile(kSource, {.targets = {Package::Target::Wgsl, Package::Target::Spirv}, .port = Compiler::PortTool{.from = Package::Target::Spirv, .command = {"cmake", "-E", "copy"}}});

    const Package::Code& spirv = codeFor(package, Package::Target::Spirv);
    const Package::Code& port = codeFor(package, Package::Target::Port);
    EXPECT_EQ(package.programs[0].targets.back().target, Package::Target::Port);
    EXPECT_EQ(package.sources[static_cast<std::size_t>(port.vertex.source)].target, Package::Target::Port);
    EXPECT_EQ(vertexOf(package, Package::Target::Port), vertexOf(package, Package::Target::Spirv));
    EXPECT_EQ(fragmentOf(package, Package::Target::Port), fragmentOf(package, Package::Target::Spirv));
    EXPECT_EQ(port.textures, spirv.textures);
    EXPECT_EQ(port.vertex.entry, spirv.vertex.entry);
    EXPECT_THROW(static_cast<void>(compile(kSource, {.port = Compiler::PortTool{.command = {"cmake", "-E", "false"}}})), std::runtime_error);
    EXPECT_THROW(static_cast<void>(compile(kSource, {.targets = {Package::Target::Port}})), std::invalid_argument);
}

TEST_F(TargetTest, SpirvModulesPassTheValidatorOfVulkan) {
    const Package package = compile(kSource);

    EXPECT_EQ(TargetValidator::validateSpirv(vertexOf(package, Package::Target::Spirv)), "");
    EXPECT_EQ(TargetValidator::validateSpirv(fragmentOf(package, Package::Target::Spirv)), "");
}

TEST_F(TargetTest, EveryTargetSamplesCubeArrays) {
    const Package package = compile(kCubeArraySource);

    const std::string& metal = fragmentOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(metal, "texturecube_array<float> probe_texture [[texture(0)]]")) << metal;
    EXPECT_TRUE(contains(metal, "texturecube_array<float> shadow_texture [[texture(1)]]")) << metal;
    EXPECT_TRUE(contains(metal, "spvDepthCast(shadow_texture).sample_compare(")) << metal;
    const std::string& hlsl = fragmentOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(hlsl, "TextureCubeArray<float4> probe_texture : register(t2);")) << hlsl;
    EXPECT_TRUE(contains(hlsl, "TextureCubeArray<float4> shadow_texture : register(t5);")) << hlsl;
    EXPECT_TRUE(contains(hlsl, "SamplerComparisonState shadow_sampler : register(s3);")) << hlsl;
    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_TRUE(contains(fragmentOf(package, target), "samplerCubeArray probe_texture_probe_sampler;")) << fragmentOf(package, target);
        EXPECT_TRUE(contains(fragmentOf(package, target), "samplerCubeArrayShadow shadow_texture_shadow_sampler;")) << fragmentOf(package, target);
    }
    const std::string& wgsl = fragmentOf(package, Package::Target::Wgsl);
    EXPECT_TRUE(contains(wgsl, "@group(1u) @binding(2u) var probe_texture : texture_cube_array<f32>;")) << wgsl;
    EXPECT_TRUE(contains(wgsl, "@group(1u) @binding(5u) var shadow_texture : texture_depth_cube_array;")) << wgsl;
    const std::optional<std::string> spirv = SpirvModule::disassemble(fragmentOf(package, Package::Target::Spirv));
    ASSERT_TRUE(spirv);
    EXPECT_TRUE(contains(*spirv, "OpCapability SampledCubeArray")) << *spirv;
    EXPECT_TRUE(contains(*spirv, "OpDecorate %shadow_texture Binding 5")) << *spirv;
}

TEST_F(TargetTest, CubeArraysKeepTheBindingsOfEveryTarget) {
    const Package package = compile(kCubeArraySource);

    const Bindings textures = {{2, {.binding = 0}}, {5, {.binding = 1}}};
    const Bindings samplers = {{1, {.binding = 0}}, {3, {.binding = 1}}};
    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
        EXPECT_EQ(codeFor(package, target).textures, textures);
        EXPECT_EQ(codeFor(package, target).samplers, samplers);
    }
    EXPECT_EQ(codeFor(package, Package::Target::Hlsl5).textures, (Bindings{{2, {.binding = 2}}, {5, {.binding = 5}}}));
    EXPECT_EQ(codeFor(package, Package::Target::Hlsl5).samplers, (Bindings{{1, {.binding = 1}}, {3, {.binding = 3}}}));
    for (const Package::Target target : {Package::Target::Wgsl, Package::Target::Spirv}) {
        EXPECT_EQ(codeFor(package, target).textures, (Bindings{{2, {.set = 1, .binding = 2}}, {5, {.set = 1, .binding = 5}}}));
        EXPECT_EQ(codeFor(package, target).samplers, (Bindings{{1, {.set = 1, .binding = 65}}, {3, {.set = 1, .binding = 67}}}));
    }
    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_TRUE(codeFor(package, target).textures.empty());
        EXPECT_FALSE(contains(fragmentOf(package, target), "binding")) << fragmentOf(package, target);
    }
}

// GLSL ES 3.00 has no cube arrays, so only a program that declares one takes GLSL ES 3.20 for both of its stages, where cube arrays need no extension.
TEST_F(TargetTest, GlslEsTakesVersion320OnlyForProgramsWithCubeArrays) {
    const Package package = compile(kCubeArraySource);

    ASSERT_EQ(package.programs.size(), 2U);
    const Package::Code& probe = codeFor(package, Package::Target::Glsl300es);
    const Package::Code& plain = *std::ranges::find(package.programs[1].targets, Package::Target::Glsl300es, &Package::Code::target);
    for (const Package::Function* function : {&probe.vertex, &probe.fragment}) {
        const std::string& text = sourceOf(package, *function);
        EXPECT_TRUE(text.starts_with("#version 320 es\n")) << text;
        EXPECT_FALSE(contains(text, "#extension")) << text;
    }
    for (const Package::Function* function : {&plain.vertex, &plain.fragment}) {
        EXPECT_TRUE(sourceOf(package, *function).starts_with("#version 300 es\n")) << sourceOf(package, *function);
    }
    EXPECT_TRUE(contains(sourceOf(package, probe.fragment), "precision highp float;"));
    EXPECT_TRUE(contains(sourceOf(package, probe.fragment), "precision highp int;"));
    EXPECT_TRUE(contains(sourceOf(package, probe.fragment), "uniform highp samplerCubeArray probe_texture_probe_sampler;")) << sourceOf(package, probe.fragment);
    EXPECT_TRUE(contains(sourceOf(package, probe.vertex), "layout(location = 0) in vec3 corner;")) << sourceOf(package, probe.vertex);
    EXPECT_TRUE(sourceOf(package, codeFor(package, Package::Target::Glsl430).fragment).starts_with("#version 430\n"));
}

TEST_F(TargetTest, CubeArraySourcesPassTheirCompilersAndValidators) {
    const Package package = compile(kCubeArraySource);

    for (const Package::Program& program : package.programs) {
        for (const Package::Code& code : program.targets) {
            const std::string& vertex = sourceOf(package, code.vertex);
            const std::string& fragment = sourceOf(package, code.fragment);
            if (Package::isGlsl(code.target)) {
                EXPECT_EQ(TargetValidator::validateGlsl(vertex, fragment), "") << program.name << " " << Package::targetName(code.target);
            } else if (code.target == Package::Target::Wgsl) {
                EXPECT_EQ(TargetValidator::validateWgsl(vertex), "") << program.name;
                EXPECT_EQ(TargetValidator::validateWgsl(fragment), "") << program.name;
            } else if (code.target == Package::Target::Spirv) {
                EXPECT_EQ(TargetValidator::validateSpirv(vertex), "") << program.name;
                EXPECT_EQ(TargetValidator::validateSpirv(fragment), "") << program.name;
            }
        }
    }
}

TEST_F(TargetTest, CubeArrayMetalSourcesPassTheMetalCompilerWhenItIsInstalled) {
    if (!TargetValidator::canValidateMetal()) {
        GTEST_SKIP() << "The Metal toolchain of Xcode is not installed, so the Metal sources are not compiled.";
    }
    const Package package = compile(kCubeArraySource);

    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
        EXPECT_EQ(TargetValidator::validateMetal({vertexOf(package, target), fragmentOf(package, target)}, target), "") << Package::targetName(target);
    }
}

TEST_F(TargetTest, CubeArrayHlslSourcesPassFxcWhenItIsInstalled) {
    if (!TargetValidator::canValidateHlsl()) {
        GTEST_SKIP() << "The HLSL compiler \"fxc\" is not on the path, so the HLSL sources are not compiled.";
    }
    const Package package = compile(kCubeArraySource);

    const Package::Code& code = codeFor(package, Package::Target::Hlsl5);
    for (const Package::Function* function : {&code.vertex, &code.fragment}) {
        EXPECT_EQ(TargetValidator::validateHlsl(sourceOf(package, *function), function->profile, function->entry), "") << function->profile;
    }
}

// GLSL ES 3.00 has no multisampled textures, so only a program that declares one takes GLSL ES 3.10 for both of its stages.
TEST_F(TargetTest, GlslEsTakesVersion310OnlyForProgramsWithMultisampledTextures) {
    const Package package = compile(kMultisampleSource);

    ASSERT_EQ(package.programs.size(), 2U);
    const Package::Code& samples = codeFor(package, Package::Target::Glsl300es);
    const Package::Code& plain = *std::ranges::find(package.programs[1].targets, Package::Target::Glsl300es, &Package::Code::target);
    for (const Package::Function* function : {&samples.vertex, &samples.fragment}) {
        EXPECT_TRUE(sourceOf(package, *function).starts_with("#version 310 es\n")) << sourceOf(package, *function);
    }
    for (const Package::Function* function : {&plain.vertex, &plain.fragment}) {
        EXPECT_TRUE(sourceOf(package, *function).starts_with("#version 300 es\n")) << sourceOf(package, *function);
    }
}

// The code of GLSL ES 3.00 that reads the samples of a multisampled texture takes the version of GLSL ES 3.10, the same text as the code of that target, while each target keeps a source of its own, which only the kinds of Metal share.
TEST_F(TargetTest, KeepsTheSourcesOfEachTargetApart) {
    const Package package = compile(kMultisampleSource);

    EXPECT_EQ(sourceOf(package, codeFor(package, Package::Target::Glsl300es).fragment), sourceOf(package, codeFor(package, Package::Target::Glsl310es).fragment));
    for (const Package::Program& program : package.programs) {
        for (const Package::Code& code : program.targets) {
            for (const Package::Function* function : {&code.vertex, &code.fragment}) {
                const Package::Target owner = package.sources.at(static_cast<std::size_t>(function->source)).target;
                const bool metal = static_cast<int>(owner) <= static_cast<int>(Package::Target::MslIosSimulator) && static_cast<int>(code.target) <= static_cast<int>(Package::Target::MslIosSimulator);
                EXPECT_TRUE(owner == code.target || metal) << program.name << " " << Package::targetName(code.target);
            }
        }
    }
}

TEST_F(TargetTest, EveryTargetReadsTheSamplesOfMultisampledTextures) {
    const Package package = compile(kMultisampleSource);

    EXPECT_EQ(package.programs[0].targets.front().layout.textures.at(0).type, Package::TextureType::Texture2DMultisample);
    EXPECT_EQ(package.programs[0].targets.front().layout.textures.at(0).sampleType, Package::SampleType::UnfilterableFloat);
    const std::string& metal = fragmentOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(metal, "texture2d_ms<float> view_samples [[texture(0)]]")) << metal;
    EXPECT_TRUE(contains(metal, "view_samples.read(")) << metal;
    const std::string& hlsl = fragmentOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(hlsl, "Texture2DMS<float4> view_samples : register(t3);")) << hlsl;
    EXPECT_TRUE(contains(hlsl, "view_samples.Load(")) << hlsl;
    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_TRUE(contains(fragmentOf(package, target), "sampler2DMS view_samples_samples_sampler;")) << fragmentOf(package, target);
    }
    const std::string& wgsl = fragmentOf(package, Package::Target::Wgsl);
    EXPECT_TRUE(contains(wgsl, "@group(1u) @binding(3u) var view_samples : texture_multisampled_2d<f32>;")) << wgsl;
    EXPECT_TRUE(contains(wgsl, "textureLoad(view_samples, ")) << wgsl;
    const std::optional<std::string> spirv = SpirvModule::disassemble(fragmentOf(package, Package::Target::Spirv));
    ASSERT_TRUE(spirv);
    EXPECT_TRUE(contains(*spirv, "OpImageFetch")) << *spirv;
    for (const Package::Code& code : package.programs[0].targets) {
        const std::string& vertex = sourceOf(package, code.vertex);
        const std::string& fragment = sourceOf(package, code.fragment);
        if (Package::isGlsl(code.target)) {
            EXPECT_EQ(TargetValidator::validateGlsl(vertex, fragment), "") << Package::targetName(code.target);
        } else if (code.target == Package::Target::Wgsl) {
            EXPECT_EQ(TargetValidator::validateWgsl(fragment), "");
        } else if (code.target == Package::Target::Spirv) {
            EXPECT_EQ(TargetValidator::validateSpirv(fragment), "");
        }
    }
}

// WebGPU binds a texture of the sample type "depth" only to a depth texture of WGSL, so a depth texture that no sampler compares is one too, while a texture of floats of the same GLSL type stays a texture of floats.
TEST_F(TargetTest, WgslReadsTheTexelsOfDepthTexturesFromDepthTextures) {
    const Package package = compile(kDepthFetchSource);

    EXPECT_EQ(package.programs[0].targets.front().layout.textures.at(0).sampleType, Package::SampleType::Depth);
    const std::string& wgsl = fragmentOf(package, Package::Target::Wgsl);
    EXPECT_TRUE(contains(wgsl, "@group(1u) @binding(0u) var depth_image : texture_depth_2d;")) << wgsl;
    EXPECT_TRUE(contains(wgsl, "@group(1u) @binding(1u) var color_image : texture_2d<f32>;")) << wgsl;
    EXPECT_TRUE(contains(wgsl, "textureLoad(depth_image, ")) << wgsl;
    EXPECT_EQ(TargetValidator::validateWgsl(wgsl), "");
}

TEST_F(TargetTest, MultisampledMetalAndHlslSourcesPassTheirCompilersWhenTheyAreInstalled) {
    if (!TargetValidator::canValidateMetal() && !TargetValidator::canValidateHlsl()) {
        GTEST_SKIP() << "Neither the Metal toolchain of Xcode nor the HLSL compiler \"fxc\" is installed, so the Metal and HLSL sources are not compiled.";
    }
    const Package package = compile(kMultisampleSource);

    if (TargetValidator::canValidateMetal()) {
        for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
            EXPECT_EQ(TargetValidator::validateMetal({vertexOf(package, target), fragmentOf(package, target)}, target), "") << Package::targetName(target);
        }
    }
    if (TargetValidator::canValidateHlsl()) {
        const Package::Code& code = codeFor(package, Package::Target::Hlsl5);
        for (const Package::Function* function : {&code.vertex, &code.fragment}) {
            EXPECT_EQ(TargetValidator::validateHlsl(sourceOf(package, *function), function->profile, function->entry), "") << function->profile;
        }
    }
}

// Metal numbers the storage buffers of a stage after its uniform blocks, HLSL binds them as shader resources past the textures, GLSL at their slots, and SPIR-V and WGSL in set 1 past the textures.
TEST_F(TargetTest, EveryTargetBindsStorageBuffers) {
    const Package package = compile(kStorageSource);

    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
        const Package::Code& code = codeFor(package, target);
        EXPECT_EQ(code.blocks, (Bindings{{1, {.binding = 0}}}));
        EXPECT_EQ(code.storageBuffers, (Bindings{{0, {.binding = 0}}, {3, {.binding = 1}}}));
    }
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::MslMacos), "[[buffer(1)]]")) << vertexOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(fragmentOf(package, Package::Target::MslMacos), "[[buffer(0)]]")) << fragmentOf(package, Package::Target::MslMacos);

    EXPECT_EQ(codeFor(package, Package::Target::Hlsl5).storageBuffers, (Bindings{{0, {.binding = 32}}, {3, {.binding = 35}}}));
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::Hlsl5), "ByteAddressBuffer")) << vertexOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::Hlsl5), "register(t35)")) << vertexOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(fragmentOf(package, Package::Target::Hlsl5), "register(t32)")) << fragmentOf(package, Package::Target::Hlsl5);

    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl310es}) {
        EXPECT_EQ(codeFor(package, target).storageBuffers, (Bindings{{0, {.binding = 0}}, {3, {.binding = 3}}})) << Package::targetName(target);
        EXPECT_TRUE(contains(vertexOf(package, target), "layout(binding = 3, std430) readonly buffer instances")) << vertexOf(package, target);
        EXPECT_TRUE(contains(fragmentOf(package, target), "layout(binding = 0, std430) readonly buffer lights")) << fragmentOf(package, target);
    }
    EXPECT_TRUE(vertexOf(package, Package::Target::Glsl310es).starts_with("#version 310 es\n")) << vertexOf(package, Package::Target::Glsl310es);
    EXPECT_TRUE(codeFor(package, Package::Target::Glsl300es).storageBuffers.empty());
    EXPECT_TRUE(fragmentOf(package, Package::Target::Glsl300es).starts_with("#version 300 es\n")) << fragmentOf(package, Package::Target::Glsl300es);

    const Bindings sets = {{0, {.set = 1, .binding = 32}}, {3, {.set = 1, .binding = 35}}};
    EXPECT_EQ(codeFor(package, Package::Target::Wgsl).storageBuffers, sets);
    EXPECT_EQ(codeFor(package, Package::Target::Spirv).storageBuffers, sets);
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::Wgsl), "@group(1u) @binding(35u) var<storage, read>")) << vertexOf(package, Package::Target::Wgsl);
    EXPECT_TRUE(contains(fragmentOf(package, Package::Target::Wgsl), "@group(1u) @binding(32u) var<storage, read>")) << fragmentOf(package, Package::Target::Wgsl);
    const std::optional<std::string> spirv = SpirvModule::disassemble(fragmentOf(package, Package::Target::Spirv));
    ASSERT_TRUE(spirv);
    EXPECT_TRUE(contains(*spirv, "DescriptorSet 1")) << *spirv;
    EXPECT_TRUE(contains(*spirv, "Binding 32")) << *spirv;
}

TEST_F(TargetTest, StorageBufferSourcesPassTheirCompilersAndValidators) {
    const Package package = compile(kStorageSource);

    for (const Package::Code& code : package.programs[0].targets) {
        const std::string& vertex = sourceOf(package, code.vertex);
        const std::string& fragment = sourceOf(package, code.fragment);
        if (Package::isGlsl(code.target)) {
            EXPECT_EQ(TargetValidator::validateGlsl(vertex, fragment), "") << Package::targetName(code.target);
        } else if (code.target == Package::Target::Wgsl) {
            EXPECT_EQ(TargetValidator::validateWgsl(vertex), "");
            EXPECT_EQ(TargetValidator::validateWgsl(fragment), "");
        } else if (code.target == Package::Target::Spirv) {
            EXPECT_EQ(TargetValidator::validateSpirv(vertex), "");
            EXPECT_EQ(TargetValidator::validateSpirv(fragment), "");
        }
    }
}

TEST_F(TargetTest, StorageBufferMetalAndHlslSourcesPassTheirCompilersWhenTheyAreInstalled) {
    if (!TargetValidator::canValidateMetal() && !TargetValidator::canValidateHlsl()) {
        GTEST_SKIP() << "Neither the Metal toolchain of Xcode nor the HLSL compiler \"fxc\" is installed, so the Metal and HLSL sources are not compiled.";
    }
    const Package package = compile(kStorageSource);

    if (TargetValidator::canValidateMetal()) {
        for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
            EXPECT_EQ(TargetValidator::validateMetal({vertexOf(package, target), fragmentOf(package, target)}, target), "") << Package::targetName(target);
        }
    }
    if (TargetValidator::canValidateHlsl()) {
        const Package::Code& code = codeFor(package, Package::Target::Hlsl5);
        for (const Package::Function* function : {&code.vertex, &code.fragment}) {
            EXPECT_EQ(TargetValidator::validateHlsl(sourceOf(package, *function), function->profile, function->entry), "") << function->profile;
        }
    }
}

} // namespace haylen::shaderc::test
