#include <algorithm>
#include <array>
#include <bit>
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

#include "haylen/shaderc/PackageReader.hpp"
#include "haylen/shaderc/PackageWriter.hpp"
#include "support/CompilerFixture.hpp"
#include "support/DxilContainer.hpp"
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

    // A compute program with workgroups of 8 by 8 that reads a uniform block, a texture and a storage buffer, writes an image and a storage buffer with an atomic, and reads and writes an image, through memory that its workgroup shares.
    static constexpr std::string_view kComputeSource = R"(@cs blur_cs
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding=0) uniform blur_params {
    vec4 weights;
};
layout(binding=0) uniform texture2D source_texture;
layout(binding=0) uniform sampler source_sampler;
layout(binding=1, rgba8) uniform writeonly image2D target_image;
layout(binding=2, r32ui) uniform uimage2D count_image;
layout(binding=0) readonly buffer offsets_buffer {
    vec4 offsets[];
};
layout(binding=1) buffer totals_buffer {
    uint count;
    uint sums[];
};
shared vec4 tile[64];
void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
    tile[gl_LocalInvocationIndex] = texelFetch(sampler2D(source_texture, source_sampler), pixel, 0) * weights.x + offsets[gl_LocalInvocationIndex];
    barrier();
    imageStore(target_image, pixel, tile[(gl_LocalInvocationIndex + 1u) % 64u]);
    uint before = imageLoad(count_image, pixel).x;
    imageStore(count_image, pixel, uvec4(before + 1u));
    atomicAdd(count, 1u);
    sums[pixel.x] = before;
}
@end
@program blur blur_cs
)";

    // A compute program that sums values across its subgroup, and a program whose fragment stage takes the largest value of its subgroup.
    static constexpr std::string_view kSubgroupSource = R"(@cs sum_cs
@requires subgroups
layout(local_size_x = 64) in;
layout(binding=0) buffer values_buffer {
    float values[];
};
void main() {
    float total = subgroupAdd(values[gl_GlobalInvocationID.x]);
    if (subgroupElect()) {
        values[gl_GlobalInvocationID.x] = total;
    }
}
@end
@vs main_vs
in vec2 corner;
out vec2 place;
void main() {
    place = corner;
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
@requires subgroups
in vec2 place;
out vec4 frag_color;
void main() {
    frag_color = vec4(subgroupMax(place.x));
}
@end
@program sum sum_cs
@program main main_vs main_fs
)";

    // A program whose vertex stage picks the matrix of the view of a pass of two views.
    static constexpr std::string_view kMultiviewSource = R"(@vs main_vs
@requires multiview
layout(binding=0) uniform views_params {
    mat4 view_projections[2];
};
in vec3 position;
void main() {
    gl_Position = view_projections[gl_ViewIndex] * vec4(position, 1.0);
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

    // A program whose stages share the block at slot 2, while the vertex stage reads the block at slot 0 alone and the fragment stage the block at slot 3 alone.
    static constexpr std::string_view kSharedBlockSource = R"(@block frame_block
layout(binding=2) uniform frame_params {
    vec4 tint;
};
@end
@vs main_vs
@include_block frame_block
layout(binding=0) uniform vertex_params {
    vec4 offset;
};
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0) + offset + tint;
}
@end
@fs main_fs
@include_block frame_block
layout(binding=3) uniform fragment_params {
    vec4 scale;
};
out vec4 frag_color;
void main() {
    frag_color = tint * scale;
}
@end
@program main main_vs main_fs
)";

    static constexpr std::string_view kInstanceIndexSource = R"(@vs main_vs
void main() {
    gl_Position = vec4(float(gl_InstanceIndex), float(gl_VertexIndex), 0.0, 1.0);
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

    static std::vector<Package::Target> targetsOf(const Package::Program& program) {
        std::vector<Package::Target> targets;
        for (const Package::Code& code : program.targets) {
            targets.push_back(code.target);
        }
        return targets;
    }

    static constexpr std::string_view kLoopSource = R"(@vs main_vs
in vec2 position;
out float shade;
void main() {
    shade = position.x;
    gl_Position = vec4(position, 0.0, 1.0);
}
@end
@fs main_fs
in float shade;
out vec4 frag_color;
float first_above(float limit) {
    for (int index = 0; index < 8; ++index) {
        float value = float(index) * shade;
        if (value < limit) {
            continue;
        }
        switch (index) {
        case 3:
            continue;
        case 5:
            return -value;
        default:
            break;
        }
        if (value > 4.0) {
            return value;
        }
    }
    return 0.0;
}
void main() {
    float sum = 0.0;
    int count = 0;
    do {
        ++count;
        if (count == 2) continue;
        sum += first_above(float(count));
        if (sum > 10.0) {
            frag_color = vec4(1.0);
            return;
        }
    } while (count < 4);
    frag_color = vec4(sum);
}
@end
@program main main_vs main_fs
)";

    // Tells whether code holds a "continue" or a "return" inside a loop, as the translators write loops: a header line that starts with "for (" or "while (", or is "do", and then a line with the brace that opens the body.
    [[nodiscard]] static bool leavesLoops(const std::string& code) {
        std::vector<bool> scopes;
        bool header = false;
        std::size_t start = 0;
        while (start < code.size()) {
            const std::size_t end = std::min(code.find('\n', start), code.size());
            std::string_view line = std::string_view(code).substr(start, end - start);
            start = end + 1;
            line.remove_prefix(std::min(line.find_first_not_of(' '), line.size()));
            if (line == "{") {
                scopes.push_back(header || (!scopes.empty() && scopes.back()));
                header = false;
                continue;
            }
            if (line.starts_with("}") && !scopes.empty()) {
                scopes.pop_back();
            }
            const bool looping = !scopes.empty() && scopes.back();
            if (looping && (line.starts_with("continue;") || line.starts_with("return"))) {
                return true;
            }
            header = line.starts_with("for (") || line.starts_with("while (") || line == "do";
        }
        return false;
    }

    static std::string computeOf(const Package& package, Package::Target target) {
        return package.sources[static_cast<std::size_t>(codeFor(package, target).compute.source)].code.read();
    }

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

    static std::string vertexOf(const Package& package, Package::Target target) {
        return package.sources[static_cast<std::size_t>(codeFor(package, target).vertex.source)].code.read();
    }

    static std::string fragmentOf(const Package& package, Package::Target target) {
        return package.sources[static_cast<std::size_t>(codeFor(package, target).fragment.source)].code.read();
    }

    static std::string sourceOf(const Package& package, const Package::Function& function) {
        return package.sources[static_cast<std::size_t>(function.source)].code.read();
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

    const std::string vertex = vertexOf(package, Package::Target::MslMacos);
    const std::string fragment = fragmentOf(package, Package::Target::MslMacos);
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

    const std::string vertex = vertexOf(package, Package::Target::Hlsl5);
    const std::string fragment = fragmentOf(package, Package::Target::Hlsl5);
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

    const std::string vertex = vertexOf(package, Package::Target::Wgsl);
    const std::string fragment = fragmentOf(package, Package::Target::Wgsl);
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
    const std::string fragment = fragmentOf(package, Package::Target::Hlsl5);
    EXPECT_EQ(count(fragment, R"(\bddx\()"), 0) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddy\()"), 0) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddx_fine\()"), 4) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddy_fine\()"), 4) << fragment;
    EXPECT_EQ(count(fragment, R"(\babs\(ddx_fine\()"), 2) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddx_coarse\()"), 1) << fragment;
    EXPECT_EQ(count(fragment, R"(\bddy_coarse\()"), 1) << fragment;
    EXPECT_EQ(count(fragment, R"(\bfwidth\()"), 1) << fragment;
}

// The variants that differ only in constants share one code and one reflection on the targets that specialize them, which keep the constant at the id of its feature, while the other targets fold the value of each variant, so the variant without fog never reads its color there.
TEST_F(TargetTest, ConstantsShareOneCodeOnTheTargetsThatSpecializeThem) {
    // clang-format off
    const Package package = compile(R"(@feature lit HAYLEN_LIT
@constant fog HAYLEN_FOG
@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding=0) uniform fog_params {
    vec4 fog_color;
};
out vec4 frag_color;
void main() {
    vec4 color = vec4(1.0);
    if (HAYLEN_FOG) {
        color = mix(color, fog_color, 0.5);
    }
    frag_color = color;
}
@end
@program main main_vs main_fs
@variants main [lit] [fog]
)");
    // clang-format on

    ASSERT_EQ(package.features.size(), 2U);
    EXPECT_TRUE(package.features[1].defines.empty());
    EXPECT_EQ(package.features[1].constant, "HAYLEN_FOG");
    ASSERT_EQ(package.programs.size(), 4U);
    const Package::Program& plain = package.programs[0];
    const Package::Program& fogged = *std::ranges::find(package.programs, "main_fog", &Package::Program::name);
    for (const Package::Target target : Package::kTargets) {
        const Package::Code& first = *std::ranges::find(plain.targets, target, &Package::Code::target);
        const Package::Code& second = *std::ranges::find(fogged.targets, target, &Package::Code::target);
        EXPECT_EQ(first.fragment.source == second.fragment.source, Package::specializes(target)) << Package::targetName(target);
        EXPECT_EQ(first.layout == second.layout, Package::specializes(target)) << Package::targetName(target);
    }

    const std::string metal = fragmentOf(package, Package::Target::MslMacos);
    const std::string wgsl = fragmentOf(package, Package::Target::Wgsl);
    const std::string hlsl = fragmentOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(metal, "[[function_constant(1)]]")) << metal;
    EXPECT_EQ(count(wgsl, R"(@id\(1\) override \w+ ?: ?bool)"), 1) << wgsl;
    EXPECT_FALSE(contains(hlsl, "HAYLEN_FOG")) << hlsl;
    EXPECT_EQ(TargetValidator::validateWgsl(wgsl), "");
    EXPECT_EQ(TargetValidator::validateSpirv(fragmentOf(package, Package::Target::Spirv)), "");
    EXPECT_EQ(TargetValidator::validateGlsl(vertexOf(package, Package::Target::Glsl300es), fragmentOf(package, Package::Target::Glsl300es)), "");
    if (TargetValidator::canValidateMetal()) {
        EXPECT_EQ(TargetValidator::validateMetal({metal}, Package::Target::MslMacos), "");
    }
}

// A branch that the constant of a variant leaves out takes the functions and the tables that only it reads with it, on every target that compiles the value.
TEST_F(TargetTest, ConstantsLeaveOutTheBranchesThatAVariantNeverTakes) {
    // clang-format off
    const Package package = compile(R"(@constant fog HAYLEN_FOG
@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding=0) uniform fog_params {
    vec4 fog_color;
    vec4 fog_mode;
};
const float kWeights[4] = float[4](0.125, 0.375, 0.625, 0.875);
out vec4 frag_color;
float thicken(float amount) {
    float sum = 0.0;
    for (int index = 0; index < 4; ++index) {
        sum += kWeights[index] * amount;
    }
    return sum;
}
void main() {
    vec4 color = vec4(1.0);
    if (HAYLEN_FOG) {
        if (fog_mode.x > 0.5) {
            color = mix(color, fog_color, thicken(fog_mode.y));
        }
    }
    frag_color = color * fog_mode.z;
}
@end
@program main main_vs main_fs
@variants main [fog]
)");
    // clang-format on

    ASSERT_EQ(package.programs.size(), 2U);
    for (const Package::Target target : {Package::Target::Hlsl5, Package::Target::Glsl430, Package::Target::Glsl300es, Package::Target::Glsl310es}) {
        const std::string plain = sourceOf(package, std::ranges::find(package.programs[0].targets, target, &Package::Code::target)->fragment);
        const std::string fogged = sourceOf(package, std::ranges::find(package.programs[1].targets, target, &Package::Code::target)->fragment);
        EXPECT_EQ(count(plain, R"(\bif\b|\bfor\b|thicken|0\.375)"), 0) << plain;
        EXPECT_EQ(count(fogged, R"(\bif\b)"), 1) << fogged;
        EXPECT_TRUE(contains(fogged, "thicken")) << fogged;
        EXPECT_TRUE(contains(fogged, "0.375")) << fogged;
    }
}

// A constant that every variant leaves out is no specialization constant, whether no variant ever takes it or the options leave its feature out, so the code of every target holds no branch of it.
TEST_F(TargetTest, ConstantsThatNoVariantTakesCompileTheirValueOnEveryTarget) {
    // clang-format off
    const std::string source = R"(@constant fog HAYLEN_FOG
@constant haze HAYLEN_HAZE
@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding=0) uniform fog_params {
    vec4 fog_color;
};
out vec4 frag_color;
void main() {
    vec4 color = fog_color;
    if (HAYLEN_FOG) {
        color *= 0.375;
    }
    if (HAYLEN_HAZE) {
        color *= 0.625;
    }
    frag_color = color;
}
@end
@program main main_vs main_fs
@variants main [fog]
)";
    // clang-format on

    const Package taken = compile(source);
    const Package left = compile(source, {.without = {"fog"}});
    ASSERT_EQ(taken.programs.size(), 2U);
    ASSERT_EQ(left.programs.size(), 1U);
    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::Wgsl}) {
        const std::string both = fragmentOf(taken, target);
        const std::string none = fragmentOf(left, target);
        EXPECT_EQ(count(both, R"(function_constant\(|@id\()"), 1) << both;
        EXPECT_TRUE(contains(both, "0.375")) << both;
        EXPECT_FALSE(contains(both, "0.625")) << both;
        EXPECT_EQ(count(none, R"(function_constant\(|@id\(|0\.375|0\.625)"), 0) << none;
    }
}

// A branch that "--without" leaves out can hold the only reader of a global variable, whose writes then leave too, also in a stage that still calls functions.
TEST_F(TargetTest, GlobalVariablesThatNothingReadsLeaveWithTheirWrites) {
    // clang-format off
    const std::string source = R"(@constant fog HAYLEN_FOG
@vs main_vs
in vec2 corner;
out vec2 place;
void main() {
    place = corner;
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding=0) uniform fog_params {
    vec4 fog_color;
};
in vec2 place;
out vec4 frag_color;
vec2 slope = vec2(0.0);
float total = 0.0;
void add(float amount) {
    total += amount * fog_color.a;
}
void main() {
    slope = dFdx(place);
    vec4 color = fog_color;
    if (HAYLEN_FOG) {
        color *= slope.x;
    }
    add(0.25);
    add(color.r);
    frag_color = color * total;
}
@end
@program main main_vs main_fs
@variants main [fog]
)";
    // clang-format on
    const Package whole = compile(source);
    const Package cut = compile(source, {.without = {"fog"}});
    for (const Package::Target target : Package::kTargets) {
        if (target == Package::Target::Dxil || target == Package::Target::Spirv) {
            continue;
        }
        EXPECT_EQ(count(fragmentOf(cut, target), R"(slope|d[Ff]dx|dpdx|ddx)"), 0) << fragmentOf(cut, target);
        const Package::Program& fogged = whole.programs.at(1);
        EXPECT_GT(count(sourceOf(whole, std::ranges::find(fogged.targets, target, &Package::Code::target)->fragment), R"(d[Ff]dx|dpdx|ddx)"), 0) << Package::targetName(target);
    }
    if (TargetValidator::canValidateMetal()) {
        EXPECT_EQ(TargetValidator::validateMetal({fragmentOf(cut, Package::Target::MslMacos)}, Package::Target::MslMacos), "");
    }
}

// The numbers of a stage may equal the id of any of its results, so whether something reads a result depends on the ids of the instructions and never on a number of the code.
TEST_F(TargetTest, CallsThatNothingReadsLeaveWhateverNumbersTheStageHolds) {
    std::string numbers;
    for (int number = 1; number <= 500; ++number) {
        numbers += std::format("    sum += index * {};\n", number);
    }
    // clang-format off
    const Package package = compile(R"(@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding=0) uniform row_table {
    vec4 rows[8];
    vec4 place;
};
vec4 unread;
vec4 row(int first) {
    return rows[first];
}
void fill(int first) {
    unread = row(first + 3);
}
out vec4 frag_color;
void main() {
    int index = int(place.x);
    int sum = 0;
    fill(index);
)" + numbers + R"(    frag_color = vec4(float(sum));
}
@end
@program main main_vs main_fs
)");
    // clang-format on
    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::Hlsl5, Package::Target::Glsl300es, Package::Target::Wgsl}) {
        EXPECT_EQ(count(fragmentOf(package, target), R"(\bunread\b|\brow\(|\bfill\(|param)"), 0) << Package::targetName(target);
    }
}

// A switch gives no variant: the targets that specialize constants keep its boolean for the device, and the others hold its part with the test of the draw alone.
TEST_F(TargetTest, SwitchesLeaveTheirPartToTheDeviceWithoutAVariant) {
    // clang-format off
    const Package package = compile(R"(@constant fog HAYLEN_FOG
@switch detail HAYLEN_DETAIL
@switch tiling HAYLEN_TILING
@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding=0) uniform ground_params {
    vec4 ground_color;
    float strength;
};
layout(binding=0) uniform texture2D detail_map;
layout(binding=0) uniform sampler detail_sampler;
out vec4 frag_color;
void main() {
    vec4 color = ground_color;
    if (HAYLEN_FOG) {
        color *= 0.375;
    }
    if (HAYLEN_TILING) {
        if (strength > 0.5) {
            color *= texture(sampler2D(detail_map, detail_sampler), color.xy);
        }
    }
    frag_color = color;
}
@end
@program main main_vs main_fs
@variants main [fog]
)");
    // clang-format on

    EXPECT_EQ(package.switches, (std::vector<std::string>{"detail", "tiling"}));
    EXPECT_EQ(PackageReader::read(PackageWriter::write(package)).switches, package.switches);
    EXPECT_EQ(package.features.size(), 1U);
    ASSERT_EQ(package.programs.size(), 2U);
    EXPECT_EQ(std::countr_zero(Package::switchBit(1)), 62);
    for (const Package::Code& code : package.programs[0].targets) {
        ASSERT_TRUE(code.layout);
        EXPECT_EQ(code.layout->textures.size(), 1U) << Package::targetName(code.target);
    }

    const std::string metal = fragmentOf(package, Package::Target::MslMacos);
    const std::string wgsl = fragmentOf(package, Package::Target::Wgsl);
    EXPECT_TRUE(contains(metal, "[[function_constant(62)]]")) << metal;
    EXPECT_EQ(count(metal, R"(function_constant\()"), 2) << metal;
    EXPECT_EQ(count(wgsl, R"(@id\(62\) override \w+ ?: ?bool)"), 1) << wgsl;
    EXPECT_EQ(count(wgsl, R"(@id\()"), 2) << wgsl;
    EXPECT_EQ(TargetValidator::validateWgsl(wgsl), "");
    EXPECT_EQ(TargetValidator::validateSpirv(fragmentOf(package, Package::Target::Spirv)), "");
    if (TargetValidator::canValidateMetal()) {
        EXPECT_EQ(TargetValidator::validateMetal({metal}, Package::Target::MslMacos), "");
    }
    for (const Package::Target target : {Package::Target::Hlsl5, Package::Target::Glsl430, Package::Target::Glsl300es, Package::Target::Glsl310es}) {
        const std::string code = fragmentOf(package, target);
        EXPECT_FALSE(contains(code, "HAYLEN_TILING")) << code;
        EXPECT_EQ(count(code, R"(\bif\b)"), 1) << code;
        EXPECT_TRUE(contains(code, "detail_map")) << code;
    }
}

// The value that a stage declares "mediump" takes 16 bits where the target can tell the device so. One function leaves a loop early, the highlight stays "highp", and both precisions meet in the arguments of the calls, in either direction and through an "inout".
TEST_F(TargetTest, MediumpValuesTakeSixteenBitsOnTheTargetsThatKnowThem) {
    // clang-format off
    const std::string source = R"(@vs main_vs
in vec2 corner;
out vec2 place;
out mediump vec3 tint;
void main() {
    place = corner;
    tint = vec3(corner, 1.0);
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding=0) uniform light_params {
    vec4 colors[4];
    vec4 count;
};
layout(binding=0) uniform texture2D albedo_map;
layout(binding=0) uniform sampler albedo_sampler;
in vec2 place;
in mediump vec3 tint;
out vec4 frag_color;
mediump vec3 gather(mediump vec3 normal) {
    mediump vec3 sum = vec3(0.0);
    for (int index = 0; index < 4; ++index) {
        if (index >= int(count.x)) {
            return sum;
        }
        sum += colors[index].rgb * max(normal.z, 0.25);
    }
    return sum * 0.5;
}
float fade(float distance, inout vec3 light) {
    light *= distance;
    return distance * 0.5;
}
void main() {
    mediump vec4 albedo = texture(sampler2D(albedo_map, albedo_sampler), place);
    if (albedo.a < 0.5) {
        discard;
    }
    float highlight = pow(place.x, 32.0) * place.y;
    vec3 toward = vec3(place, 1.0);
    mediump vec3 light = gather(normalize(toward));
    mediump float faded = fade(albedo.r, light);
    frag_color = vec4(albedo.rgb * tint * light * faded + highlight, 1.0);
}
@end
@program main main_vs main_fs
)";
    // clang-format on
    const Package package = compile(source);
    const Package plain = compile(std::regex_replace(source, std::regex("mediump "), ""));

    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
        const std::string metal = fragmentOf(package, target);
        EXPECT_GT(count(metal, R"(\bhalf3?\()"), 4) << metal;
        EXPECT_EQ(count(metal, R"(float highlight|float \w+ = powr?\()"), 0) << metal;
        EXPECT_TRUE(contains(metal, "float2 place [[user(locn")) << metal;
        EXPECT_FALSE(contains(fragmentOf(plain, target), "half"));
        if (TargetValidator::canValidateMetal() && target != Package::Target::MslIosSimulator) {
            EXPECT_EQ(TargetValidator::validateMetal({metal, vertexOf(package, target)}, target), "") << metal;
        }
    }
    for (const Package::Target target : {Package::Target::Glsl300es, Package::Target::Glsl310es}) {
        const std::string glsl = fragmentOf(package, target);
        EXPECT_TRUE(contains(glsl, "mediump vec3 gather(mediump vec3 normal)")) << glsl;
        EXPECT_TRUE(contains(glsl, "in mediump vec3 tint;")) << glsl;
        EXPECT_FALSE(contains(fragmentOf(plain, target), "mediump"));
        EXPECT_EQ(TargetValidator::validateGlsl(vertexOf(package, target), glsl), "");
    }
    const std::string spirv = fragmentOf(package, Package::Target::Spirv);
    EXPECT_GT(count(SpirvModule::disassemble(spirv).value_or(""), "RelaxedPrecision"), 10);
    EXPECT_EQ(count(SpirvModule::disassemble(fragmentOf(plain, Package::Target::Spirv)).value_or(""), "RelaxedPrecision"), 0);
    EXPECT_EQ(TargetValidator::validateSpirv(spirv), "");
    for (const Package::Target target : {Package::Target::Hlsl5, Package::Target::Dxil, Package::Target::Glsl430, Package::Target::Wgsl}) {
        EXPECT_EQ(fragmentOf(package, target), fragmentOf(plain, target)) << Package::targetName(target);
    }
}

TEST_F(TargetTest, StreamFramesTakeTheFormOfEachTarget) {
    // clang-format off
    const Package package = compile(R"(@vs main_vs
in vec2 corner;
out vec2 uv;
void main() {
    uv = corner;
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding = 2, chroma = 3, conversion = 1) uniform textureFrame video; // The frame of the player.
layout(binding = 0) uniform sampler video_sampler;
in vec2 uv;
out vec4 frag_color;
void main() {
    frag_color = haylen_sampleFrame(video, video_sampler, uv);
}
@end
@program main main_vs main_fs
)");
    // clang-format on

    ASSERT_EQ(package.programs.size(), 1U);
    for (const Package::Code& code : package.programs[0].targets) {
        ASSERT_EQ(code.layout->frames.size(), 1U) << Package::targetName(code.target);
        const Package::Frame& frame = code.layout->frames[0];
        EXPECT_EQ(frame.name, "video");
        EXPECT_EQ(frame.stage, Package::Stage::Fragment);
        EXPECT_EQ(frame.texture, 2);
        const bool planes = code.target != Package::Target::Spirv && code.target != Package::Target::Wgsl;
        ASSERT_EQ(frame.planes.has_value(), planes) << Package::targetName(code.target);
        if (planes) {
            EXPECT_EQ(frame.planes->chroma, 3);
            EXPECT_EQ(frame.planes->conversion, 1);
            EXPECT_NE(std::ranges::find(code.layout->textures, 3, &Package::Texture::slot), code.layout->textures.end()) << Package::targetName(code.target);
            ASSERT_EQ(code.layout->blocks.size(), 1U);
            EXPECT_EQ(code.layout->blocks[0].slot, 1);
            EXPECT_EQ(code.layout->blocks[0].size, 64);
        } else {
            EXPECT_EQ(code.layout->textures.size(), 1U) << Package::targetName(code.target);
            EXPECT_TRUE(code.layout->blocks.empty()) << Package::targetName(code.target);
        }
    }

    const std::string wgsl = fragmentOf(package, Package::Target::Wgsl);
    EXPECT_EQ(count(wgsl, R"(var \w+ ?: ?texture_external)"), 1) << wgsl;
    EXPECT_EQ(count(wgsl, R"(\btextureSampleBaseClampToEdge\()"), 1) << wgsl;
    EXPECT_EQ(count(wgsl, R"(\btextureSampleLevel\()"), 0) << wgsl;
    EXPECT_EQ(TargetValidator::validateWgsl(wgsl), "");
    EXPECT_EQ(TargetValidator::validateSpirv(fragmentOf(package, Package::Target::Spirv)), "");
    EXPECT_EQ(TargetValidator::validateGlsl(vertexOf(package, Package::Target::Glsl300es), fragmentOf(package, Package::Target::Glsl300es)), "");
    if (TargetValidator::canValidateMetal()) {
        EXPECT_EQ(TargetValidator::validateMetal({fragmentOf(package, Package::Target::MslMacos)}, Package::Target::MslMacos), "");
    }
}

TEST_F(TargetTest, WgslTakesFineDerivativesExceptTheCoarseForms) {
    const Package package = compile(kDerivativeSource, {.targets = {Package::Target::Wgsl}});

    // WebGPU may compute its plain derivatives coarsely, while the other graphics APIs compute them for every pixel.
    const std::string fragment = fragmentOf(package, Package::Target::Wgsl);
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
    const std::string vertex = vertexOf(package, Package::Target::Hlsl5);
    const std::string fragment = fragmentOf(package, Package::Target::Hlsl5);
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

TEST_F(TargetTest, StagesLeaveOutTheCallsThatChangeNothingAndWhoseResultsNothingReads) {
    // clang-format off
    const std::string source = R"(@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
out vec4 frag_color;
vec3 unread_tint(vec3 color, float share) {
    return color * share;
}
void split(vec3 color, out float first) {
    first = color.x;
}
float clip_below(float value) {
    if (value < 0.0) {
        discard;
    }
    return value;
}
void main() {
    vec3 color = gl_FragCoord.xyz;
    vec3 tint = unread_tint(color, 0.25);
    float first;
    split(color, first);
    float clipped = clip_below(color.y);
    frag_color = vec4(first);
}
@end
@program main main_vs main_fs
)";
    // clang-format on

    const Package package = compile(source);

    // The translators to Metal, HLSL and GLSL keep the names of the functions, which the reader of WGSL renames.
    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::Hlsl5, Package::Target::Glsl430}) {
        const std::string fragment = fragmentOf(package, target);
        EXPECT_FALSE(contains(fragment, "unread_tint")) << fragment;
        EXPECT_TRUE(contains(fragment, "split")) << fragment;
        EXPECT_TRUE(contains(fragment, "clip_below")) << fragment;
    }

    // The lines that a source map names are no part of what a stage reads, wherever the code stands in its file.
    for (std::size_t moved = 0; moved < 64; ++moved) {
        std::string spaced = source;
        spaced.insert(spaced.find("vec3 unread_tint"), moved, '\n');
        const std::string fragment = fragmentOf(compile(spaced, {.targets = {Package::Target::Hlsl5}, .sourceMap = true}), Package::Target::Hlsl5);
        EXPECT_FALSE(contains(fragment, "unread_tint")) << moved << " lines\n" << fragment;
    }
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
            const std::string source = package.sources[static_cast<std::size_t>(function->source)].code.read();
            const std::string text = code.target == Package::Target::Spirv ? SpirvModule::disassemble(source).value_or("") : source;
            // SPIR-V names its entry points in quotes, a DXIL container names its entry point in its table of strings, and the other targets define a function.
            std::string entry = function->entry + "(";
            if (code.target == Package::Target::Spirv) {
                entry = std::format("\"{}\"", function->entry);
            }
            if (code.target == Package::Target::Dxil) {
                entry = function->entry;
            }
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
        EXPECT_EQ(TargetValidator::validateHlsl(package.sources[static_cast<std::size_t>(function->source)].code.read(), function->profile, function->entry), "") << function->profile;
    }
}

TEST_F(TargetTest, SpirvBindsBlocksInSetZeroAndResourcesInSetOne) {
    // The SPIR-V keeps the names that its disassembly shows only with the source map.
    const Package package = compile(kSource, {.sourceMap = true});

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
    // The SPIR-V keeps the names that its disassembly shows only with the source map.
    const Package package = compile(kSource, {.sourceMap = true});

    const std::optional<std::string> vertex = SpirvModule::disassemble(vertexOf(package, Package::Target::Spirv));
    ASSERT_TRUE(vertex);
    EXPECT_TRUE(contains(*vertex, "OpDecorate %corner Location 0")) << *vertex;
    EXPECT_TRUE(contains(*vertex, "OpDecorate %tint Location 1")) << *vertex;
    EXPECT_FALSE(contains(*vertex, "OpFNegate")) << *vertex;
}

TEST_F(TargetTest, SpirvWritesModulesAsLittleEndianWords) {
    const Package package = compile(kSource, {.targets = {Package::Target::Spirv}});

    const std::string bytes = vertexOf(package, Package::Target::Spirv);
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

TEST_F(TargetTest, RewritesContinueAndReturnInsideLoopsForTheTargetsOfOpenGlEs) {
    const Package package = compile(kLoopSource, {.targets = {Package::Target::MslMacos, Package::Target::Glsl430, Package::Target::Glsl300es, Package::Target::Glsl310es}});

    // The other targets keep the loops as the source writes them.
    EXPECT_TRUE(leavesLoops(fragmentOf(package, Package::Target::MslMacos)));
    EXPECT_TRUE(leavesLoops(fragmentOf(package, Package::Target::Glsl430)));
    for (const Package::Target target : {Package::Target::Glsl300es, Package::Target::Glsl310es}) {
        const std::string fragment = fragmentOf(package, target);
        EXPECT_FALSE(leavesLoops(fragment)) << fragment;
        EXPECT_TRUE(contains(fragment, "haylen_loop_continued")) << fragment;
        EXPECT_TRUE(contains(fragment, "haylen_loop_returned")) << fragment;
        EXPECT_EQ(TargetValidator::validateGlsl(vertexOf(package, target), fragment), "") << Package::targetName(target);
    }

    // A source without such loops compiles once, so the targets of OpenGL ES share the code of the others.
    const Package plain = compile(kSource, {.targets = {Package::Target::Glsl300es}});
    EXPECT_FALSE(contains(fragmentOf(plain, Package::Target::Glsl300es), "haylen_loop_"));
}

// The compiler of Direct3D 11 refuses a "continue" inside a "switch", and only there does its HLSL take another form than the source.
TEST_F(TargetTest, RewritesAContinueInsideASwitchForHlsl) {
    // clang-format off
    const auto withLoop = [](std::string_view loop) {
        return std::format(R"(@vs main_vs
void main() {{
    gl_Position = vec4(0.0);
}}
@end
@fs main_fs
layout(binding=0) uniform loop_params {{
    ivec4 taken;
}};
out vec4 frag_color;
void main() {{
    int turns = 0;
    float travelled = 1.0;
    do {{
        turns += 2;
{}
        travelled *= 0.5;
    }} while (turns < taken.x);
    frag_color = vec4(travelled);
}}
@end
@program main main_vs main_fs
)", loop);
    };
    // clang-format on
    const Package inside = compile(withLoop("        switch (turns & 3) {\n        case 2:\n            continue;\n        default:\n            break;\n        }"));
    const std::string hlsl = fragmentOf(inside, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(hlsl, "haylen_loop_continued")) << hlsl;
    EXPECT_FALSE(contains(hlsl, "continue;")) << hlsl;
    EXPECT_FALSE(contains(fragmentOf(inside, Package::Target::MslMacos), "haylen_loop_"));
    if (TargetValidator::canValidateHlsl()) {
        EXPECT_EQ(TargetValidator::validateHlsl(hlsl, "ps_5_0", "main"), "");
    }

    const Package outside = compile(withLoop("        if ((turns & 3) == 2) {\n            continue;\n        }"));
    EXPECT_FALSE(contains(fragmentOf(outside, Package::Target::Hlsl5), "haylen_loop_"));
}

TEST_F(TargetTest, LeavesOutTheVariablesThatNothingReads) {
    constexpr std::string_view source = R"(@vs main_vs
in vec2 position;
out vec2 unread_uv;
out vec2 uv;
void main() {
    unread_uv = position * 0.5;
    uv = position;
    gl_Position = vec4(position, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding=0) uniform unused_params {
    vec4 unused_color;
};
in vec2 uv;
out vec4 frag_color;
void main() {
    float depth_written = gl_FragCoord.z;
    frag_color = vec4(uv, 0.0, 1.0);
}
@end
@program main main_vs main_fs
)";
    const Package package = compile(source, {.targets = {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::Glsl300es}});

    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos}) {
        EXPECT_FALSE(contains(vertexOf(package, target), "unread_uv")) << vertexOf(package, target);
        EXPECT_FALSE(contains(fragmentOf(package, target), "depth_written")) << fragmentOf(package, target);
        if (TargetValidator::canValidateMetal()) {
            EXPECT_EQ(TargetValidator::validateMetal({vertexOf(package, target), fragmentOf(package, target)}, target), "") << Package::targetName(target);
        }
    }

    // The reflection and the names of the blocks of the GLSL targets still hold the block that no stage reads.
    ASSERT_EQ(codeFor(package, Package::Target::Glsl300es).layout->blocks.size(), 1U);
    EXPECT_EQ(codeFor(package, Package::Target::Glsl300es).blockNames.at(0), "unused_params");
}

TEST_F(TargetTest, CompilesTheMetalLibrariesOfVisionOsFromTheCodeOfIos) {
    if (!TargetValidator::hasAppleSdk("xros") || !TargetValidator::hasAppleSdk("xrsimulator")) {
        GTEST_SKIP() << "The Metal toolchain of Xcode or the SDKs of visionOS are not installed, so no Metal library of visionOS compiles.";
    }
    const Compiler::MetalLibrary device{.target = Package::Target::MslIos, .sdk = "xros", .triple = "air64-apple-xros1.0"};
    const Compiler::MetalLibrary simulator{.target = Package::Target::MslIosSimulator, .sdk = "xrsimulator", .triple = "air64-apple-xros1.0-simulator"};
    const Package package = compile(kSource, {.targets = {Package::Target::MslIos, Package::Target::MslIosSimulator}, .metalLibraries = {device, simulator}});

    ASSERT_FALSE(package.sources.empty());
    for (const Package::Source& source : package.sources) {
        ASSERT_GE(source.library.size(), 4U) << Package::targetName(source.target);
        EXPECT_EQ(std::string(source.library.begin(), source.library.begin() + 4), "MTLB") << Package::targetName(source.target);
    }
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
    // The SPIR-V keeps the names that its disassembly shows only with the source map.
    const Package package = compile(kCubeArraySource, {.sourceMap = true});

    const std::string metal = fragmentOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(metal, "texturecube_array<float> probe_texture [[texture(0)]]")) << metal;
    EXPECT_TRUE(contains(metal, "texturecube_array<float> shadow_texture [[texture(1)]]")) << metal;
    EXPECT_TRUE(contains(metal, "spvDepthCast(shadow_texture).sample_compare(")) << metal;
    const std::string hlsl = fragmentOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(hlsl, "TextureCubeArray<float4> probe_texture : register(t2);")) << hlsl;
    EXPECT_TRUE(contains(hlsl, "TextureCubeArray<float4> shadow_texture : register(t5);")) << hlsl;
    EXPECT_TRUE(contains(hlsl, "SamplerComparisonState shadow_sampler : register(s3);")) << hlsl;
    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_TRUE(contains(fragmentOf(package, target), "samplerCubeArray probe_texture_probe_sampler;")) << fragmentOf(package, target);
        EXPECT_TRUE(contains(fragmentOf(package, target), "samplerCubeArrayShadow shadow_texture_shadow_sampler;")) << fragmentOf(package, target);
    }
    const std::string wgsl = fragmentOf(package, Package::Target::Wgsl);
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
        const std::string text = sourceOf(package, *function);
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
            const std::string vertex = sourceOf(package, code.vertex);
            const std::string fragment = sourceOf(package, code.fragment);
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

    EXPECT_EQ(package.programs[0].targets.front().layout->textures.at(0).type, Package::TextureType::Texture2DMultisample);
    EXPECT_EQ(package.programs[0].targets.front().layout->textures.at(0).sampleType, Package::SampleType::UnfilterableFloat);
    const std::string metal = fragmentOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(metal, "texture2d_ms<float> view_samples [[texture(0)]]")) << metal;
    EXPECT_TRUE(contains(metal, "view_samples.read(")) << metal;
    const std::string hlsl = fragmentOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(hlsl, "Texture2DMS<float4> view_samples : register(t3);")) << hlsl;
    EXPECT_TRUE(contains(hlsl, "view_samples.Load(")) << hlsl;
    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_TRUE(contains(fragmentOf(package, target), "sampler2DMS view_samples_samples_sampler;")) << fragmentOf(package, target);
    }
    const std::string wgsl = fragmentOf(package, Package::Target::Wgsl);
    EXPECT_TRUE(contains(wgsl, "@group(1u) @binding(3u) var view_samples : texture_multisampled_2d<f32>;")) << wgsl;
    EXPECT_TRUE(contains(wgsl, "textureLoad(view_samples, ")) << wgsl;
    const std::optional<std::string> spirv = SpirvModule::disassemble(fragmentOf(package, Package::Target::Spirv));
    ASSERT_TRUE(spirv);
    EXPECT_TRUE(contains(*spirv, "OpImageFetch")) << *spirv;
    for (const Package::Code& code : package.programs[0].targets) {
        const std::string vertex = sourceOf(package, code.vertex);
        const std::string fragment = sourceOf(package, code.fragment);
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

    EXPECT_EQ(package.programs[0].targets.front().layout->textures.at(0).sampleType, Package::SampleType::Depth);
    const std::string wgsl = fragmentOf(package, Package::Target::Wgsl);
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
        const std::string vertex = sourceOf(package, code.vertex);
        const std::string fragment = sourceOf(package, code.fragment);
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

TEST_F(TargetTest, EveryTargetButGlslEsThreeCompilesComputePrograms) {
    const Package package = compile(kComputeSource);

    ASSERT_EQ(package.programs.size(), 1U);
    EXPECT_EQ(package.programs[0].kind, Package::Kind::Compute);
    std::vector<Package::Target> targets;
    for (const Package::Code& code : package.programs[0].targets) {
        targets.push_back(code.target);
        EXPECT_EQ(code.layout->workgroupSize, (std::array<int, 3>{8, 8, 1})) << Package::targetName(code.target);
        const std::string_view profile = code.target == Package::Target::Hlsl5 ? "cs_5_0" : code.target == Package::Target::Dxil ? "cs_6_1" : "";
        EXPECT_EQ(code.compute.profile, profile) << Package::targetName(code.target);
    }
    const std::vector<Package::Target> expected = {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator, Package::Target::Hlsl5, Package::Target::Dxil, Package::Target::Glsl430, Package::Target::Glsl310es, Package::Target::Wgsl, Package::Target::Spirv};
    EXPECT_EQ(targets, expected);

    EXPECT_TRUE(contains(computeOf(package, Package::Target::MslMacos), "kernel void main0(")) << computeOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(computeOf(package, Package::Target::Hlsl5), "[numthreads(8, 8, 1)]")) << computeOf(package, Package::Target::Hlsl5);
    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl310es}) {
        EXPECT_TRUE(contains(computeOf(package, target), "layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;")) << computeOf(package, target);
    }
    EXPECT_TRUE(computeOf(package, Package::Target::Glsl310es).starts_with("#version 310 es\n")) << computeOf(package, Package::Target::Glsl310es);
    EXPECT_TRUE(contains(computeOf(package, Package::Target::Wgsl), "@compute @workgroup_size(8u, 8u, 1u)")) << computeOf(package, Package::Target::Wgsl);
}

// Metal numbers the images of a stage after its textures, HLSL binds the storage buffers that a stage writes and its images as unordered access views from register u0, GLSL binds images at their slots, and SPIR-V and WGSL bind them in set 1 past the textures.
TEST_F(TargetTest, EveryTargetBindsStorageImagesAndWrittenStorageBuffers) {
    const Package package = compile(kComputeSource);

    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
        const Package::Code& code = codeFor(package, target);
        EXPECT_EQ(code.storageBuffers, (Bindings{{0, {.binding = 1}}, {1, {.binding = 2}}}));
        EXPECT_EQ(code.images, (Bindings{{1, {.binding = 1}}, {2, {.binding = 2}}}));
    }
    EXPECT_TRUE(contains(computeOf(package, Package::Target::MslMacos), "[[texture(2)]]")) << computeOf(package, Package::Target::MslMacos);

    const Package::Code& hlsl = codeFor(package, Package::Target::Hlsl5);
    EXPECT_EQ(hlsl.storageBuffers, (Bindings{{0, {.binding = 32}}, {1, {.binding = 0}}}));
    EXPECT_EQ(hlsl.images, (Bindings{{1, {.binding = 1}}, {2, {.binding = 2}}}));
    EXPECT_TRUE(contains(computeOf(package, Package::Target::Hlsl5), "RWByteAddressBuffer")) << computeOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(computeOf(package, Package::Target::Hlsl5), "register(u2)")) << computeOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(computeOf(package, Package::Target::Hlsl5), "register(t32)")) << computeOf(package, Package::Target::Hlsl5);

    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl310es}) {
        EXPECT_EQ(codeFor(package, target).images, (Bindings{{1, {.binding = 1}}, {2, {.binding = 2}}})) << Package::targetName(target);
        EXPECT_TRUE(contains(computeOf(package, target), "layout(binding = 1, rgba8) uniform writeonly")) << computeOf(package, target);
        EXPECT_TRUE(contains(computeOf(package, target), "layout(binding = 2, r32ui) uniform")) << computeOf(package, target);
    }

    const Bindings sets = {{1, {.set = 1, .binding = 41}}, {2, {.set = 1, .binding = 42}}};
    EXPECT_EQ(codeFor(package, Package::Target::Wgsl).images, sets);
    EXPECT_EQ(codeFor(package, Package::Target::Spirv).images, sets);
    EXPECT_TRUE(contains(computeOf(package, Package::Target::Wgsl), "@group(1u) @binding(41u) var")) << computeOf(package, Package::Target::Wgsl);
    EXPECT_TRUE(contains(computeOf(package, Package::Target::Wgsl), "@group(1u) @binding(33u) var<storage, read_write>")) << computeOf(package, Package::Target::Wgsl);
    const std::optional<std::string> spirv = SpirvModule::disassemble(computeOf(package, Package::Target::Spirv));
    ASSERT_TRUE(spirv);
    EXPECT_TRUE(contains(*spirv, "Binding 42")) << *spirv;
}

TEST_F(TargetTest, ComputeSourcesPassTheirCompilersAndValidators) {
    const Package package = compile(kComputeSource);

    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl310es}) {
        EXPECT_EQ(TargetValidator::validateGlslCompute(computeOf(package, target)), "") << Package::targetName(target);
    }
    EXPECT_EQ(TargetValidator::validateWgsl(computeOf(package, Package::Target::Wgsl)), "");
    EXPECT_EQ(TargetValidator::validateSpirv(computeOf(package, Package::Target::Spirv)), "");
}

TEST_F(TargetTest, ComputeMetalAndHlslSourcesPassTheirCompilersWhenTheyAreInstalled) {
    if (!TargetValidator::canValidateMetal() && !TargetValidator::canValidateHlsl()) {
        GTEST_SKIP() << "Neither the Metal toolchain of Xcode nor the HLSL compiler \"fxc\" is installed, so the Metal and HLSL sources are not compiled.";
    }
    const Package package = compile(kComputeSource);

    if (TargetValidator::canValidateMetal()) {
        for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
            EXPECT_EQ(TargetValidator::validateMetal({computeOf(package, target)}, target), "") << Package::targetName(target);
        }
    }
    if (TargetValidator::canValidateHlsl()) {
        const Package::Function& function = codeFor(package, Package::Target::Hlsl5).compute;
        EXPECT_EQ(TargetValidator::validateHlsl(sourceOf(package, function), function.profile, function.entry), "");
    }
}

// Subgroup functions compile for SPIR-V 1.3, the SIMD-group functions of Metal and the subgroups of WGSL, while HLSL of shader model 5 and the GLSL targets have none.
TEST_F(TargetTest, ProgramsWithSubgroupFunctionsCompileOnlyForTheTargetsThatHaveThem) {
    const Package package = compile(kSubgroupSource);

    ASSERT_EQ(package.programs.size(), 2U);
    const std::vector<Package::Target> expected = {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator, Package::Target::Dxil, Package::Target::Wgsl, Package::Target::Spirv};
    EXPECT_EQ(targetsOf(package.programs[0]), expected);
    EXPECT_EQ(targetsOf(package.programs[1]), expected);

    const Package::Program& sum = package.programs[0];
    // clang-format off
    const auto sourceFor = [&package, &sum](Package::Target target) -> std::string {
        return package.sources[static_cast<std::size_t>(std::ranges::find(sum.targets, target, &Package::Code::target)->compute.source)].code.read();
    };
    // clang-format on
    const std::optional<std::vector<std::uint32_t>> words = SpirvModule::decode(sourceFor(Package::Target::Spirv));
    ASSERT_TRUE(words && words->size() > 1);
    EXPECT_EQ((*words)[1], 0x00010300U);
    const std::optional<std::string> spirv = SpirvModule::disassemble(sourceFor(Package::Target::Spirv));
    ASSERT_TRUE(spirv);
    EXPECT_TRUE(contains(*spirv, "OpCapability GroupNonUniformArithmetic")) << *spirv;
    EXPECT_TRUE(contains(sourceFor(Package::Target::MslMacos), "simd_sum(")) << sourceFor(Package::Target::MslMacos);
    EXPECT_TRUE(contains(sourceFor(Package::Target::Wgsl), "enable subgroups;")) << sourceFor(Package::Target::Wgsl);
}

TEST_F(TargetTest, SubgroupSourcesPassTheirCompilersAndValidators) {
    const Package package = compile(kSubgroupSource);

    const Package::Program& sum = package.programs[0];
    for (const Package::Code& code : sum.targets) {
        const std::string source = sourceOf(package, code.compute);
        if (code.target == Package::Target::Wgsl) {
            EXPECT_EQ(TargetValidator::validateWgsl(source), "");
        }
        if (code.target == Package::Target::Spirv) {
            EXPECT_EQ(TargetValidator::validateSpirv(source), "");
        }
    }
    const Package::Program& main = package.programs[1];
    for (const Package::Code& code : main.targets) {
        if (code.target == Package::Target::Wgsl) {
            EXPECT_EQ(TargetValidator::validateWgsl(sourceOf(package, code.fragment)), "");
        }
        if (code.target == Package::Target::Spirv) {
            EXPECT_EQ(TargetValidator::validateSpirv(sourceOf(package, code.fragment)), "");
        }
    }
}

// Metal runs SIMD-group functions from Metal Shading Language 2.1 on macOS and 2.3 on iOS, which the code of each target takes.
TEST_F(TargetTest, SubgroupMetalSourcesPassTheMetalCompilerWhenItIsInstalled) {
    if (!TargetValidator::canValidateMetal()) {
        GTEST_SKIP() << "The Metal toolchain of Xcode is not installed, so the Metal sources are not compiled.";
    }
    const Package package = compile(kSubgroupSource);

    for (const Package::Program& program : package.programs) {
        for (const Package::Code& code : program.targets) {
            const bool metal = code.target == Package::Target::MslMacos || code.target == Package::Target::MslIos || code.target == Package::Target::MslIosSimulator;
            if (!metal) {
                continue;
            }
            const int minor = code.target == Package::Target::MslMacos ? 1 : 3;
            const bool compute = program.kind == Package::Kind::Compute;
            const std::vector<std::string> sources = compute ? std::vector<std::string>{sourceOf(package, code.compute)} : std::vector<std::string>{sourceOf(package, code.vertex), sourceOf(package, code.fragment)};
            EXPECT_EQ(TargetValidator::validateMetal(sources, code.target, minor), "") << program.name << " " << Package::targetName(code.target);
        }
    }
}

// The view index reaches GLSL through the two views of the multiview extension of OpenGL, Metal through the mask of views that the pass binds at buffer 24, with Metal 2.1 on iOS, and DXIL through "SV_ViewID", while HLSL of shader model 5 and WGSL have none.
TEST_F(TargetTest, ProgramsThatReadTheViewIndexCompileOnlyForTheTargetsThatHaveIt) {
    const Package package = compile(kMultiviewSource);

    const std::vector<Package::Target> expected = {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator, Package::Target::Dxil, Package::Target::Glsl430, Package::Target::Glsl300es, Package::Target::Glsl310es, Package::Target::Spirv};
    EXPECT_EQ(targetsOf(package.programs[0]), expected);
    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es}) {
        EXPECT_TRUE(contains(vertexOf(package, target), "GL_OVR_multiview2")) << vertexOf(package, target);
        EXPECT_TRUE(contains(vertexOf(package, target), "num_views = 2")) << vertexOf(package, target);
        EXPECT_EQ(TargetValidator::validateGlsl(vertexOf(package, target), fragmentOf(package, target)), "") << Package::targetName(target);
    }
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::MslMacos), "[[buffer(24)]]")) << vertexOf(package, Package::Target::MslMacos);
    const std::optional<std::string> spirv = SpirvModule::disassemble(vertexOf(package, Package::Target::Spirv));
    ASSERT_TRUE(spirv);
    EXPECT_TRUE(contains(*spirv, "OpCapability MultiView")) << *spirv;
    EXPECT_EQ(TargetValidator::validateSpirv(vertexOf(package, Package::Target::Spirv)), "");
    if (TargetValidator::canValidateMetal()) {
        for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos}) {
            const int minor = target == Package::Target::MslMacos ? 0 : 1;
            EXPECT_EQ(TargetValidator::validateMetal({vertexOf(package, target), fragmentOf(package, target)}, target, minor), "") << Package::targetName(target);
        }
    }
}

// A tile input is an input with the attribute "color" of Metal, with Metal 2.3 on macOS, and an input attachment of SPIR-V, whose stage runs once for each sample when it reads its own.
TEST_F(TargetTest, ProgramsThatReadTheColorsOfThePassCompileOnlyForTheTargetsThatHaveThem) {
    const Package package = compile(R"(@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
@requires tileread
layout(input_attachment_index=1, binding=2) uniform subpassInputMS light;
layout(location=0) out vec4 frag_color;
layout(location=1) out vec4 frag_light;
void main() {
    vec4 color = subpassLoad(light, gl_SampleID);
    frag_color = color * 0.5;
    frag_light = color / (1.0 + color.r);
}
@end
@program main main_vs main_fs
)");

    const std::vector<Package::Target> expected = {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator, Package::Target::Spirv};
    EXPECT_EQ(targetsOf(package.programs[0]), expected);
    const std::optional<std::string> spirv = SpirvModule::disassemble(fragmentOf(package, Package::Target::Spirv));
    ASSERT_TRUE(spirv);
    EXPECT_TRUE(contains(*spirv, "OpCapability InputAttachment")) << *spirv;
    EXPECT_TRUE(contains(*spirv, "InputAttachmentIndex 1")) << *spirv;
    EXPECT_TRUE(contains(*spirv, "Binding 50")) << *spirv;
    EXPECT_TRUE(contains(*spirv, "OpCapability SampleRateShading")) << *spirv;
    EXPECT_EQ(TargetValidator::validateSpirv(fragmentOf(package, Package::Target::Spirv)), "");
    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::MslIos, Package::Target::MslIosSimulator}) {
        const std::string code = fragmentOf(package, target);
        EXPECT_TRUE(contains(code, "float4 light [[color(1)]]")) << code;
        if (TargetValidator::canValidateMetal()) {
            EXPECT_EQ(TargetValidator::validateMetal({code}, target, target == Package::Target::MslMacos ? 3 : 0), "") << Package::targetName(target);
        }
    }
}

// Every stage of the target "dxil" is a DXIL container of shader model 6.1 that DXC validated and signed, whose digest Direct3D 12 checks when it makes a program, with the wave functions of HLSL for the subgroup functions and "SV_ViewID" for the view index.
// The container of a stage holds what Direct3D 12 reads to make a pipeline, the features, the signatures, the state that the runtime validates, the bitcode and its digest, and none of the parts of debuggers and reflection.
TEST_F(TargetTest, DxilStagesAreContainersThatDxcSignedWithThePartsOfAPipelineAlone) {
    static constexpr std::array<std::string_view, 6> kPipelineParts = {"SFI0", "ISG1", "OSG1", "PSV0", "HASH", "DXIL"};
    const Package subgroups = compile(kSubgroupSource, {.targets = {Package::Target::Dxil}});
    const Package multiview = compile(kMultiviewSource, {.targets = {Package::Target::Dxil}});

    // clang-format off
    const auto expectSigned = [](const std::string& container) {
        ASSERT_GT(container.size(), 32U);
        EXPECT_EQ(container.substr(0, 4), "DXBC");
        const std::string digest = container.substr(4, 16);
        EXPECT_TRUE(std::ranges::any_of(digest, [](char byte) { return byte != 0; }));
        const std::vector<std::string> parts = DxilContainer::listParts(container);
        EXPECT_NE(std::ranges::find(parts, "DXIL"), parts.end());
        for (const std::string& part : parts) {
            EXPECT_NE(std::ranges::find(kPipelineParts, part), kPipelineParts.end()) << part;
        }
    };
    // clang-format on
    const Package::Code& sum = codeFor(subgroups, Package::Target::Dxil);
    EXPECT_EQ(sum.compute.profile, "cs_6_1");
    expectSigned(computeOf(subgroups, Package::Target::Dxil));
    const Package::Code& views = codeFor(multiview, Package::Target::Dxil);
    EXPECT_EQ(views.vertex.profile, "vs_6_1");
    EXPECT_EQ(views.fragment.profile, "ps_6_1");
    expectSigned(vertexOf(multiview, Package::Target::Dxil));
    expectSigned(fragmentOf(multiview, Package::Target::Dxil));
}

// A block that both stages read takes one binding of Metal and one register of HLSL in both, while the blocks of one stage keep counting from 0.
TEST_F(TargetTest, ABlockThatBothStagesReadTakesOneBindingInBoth) {
    const Package package = compile(kSharedBlockSource);

    const Bindings expected = {{0, {.binding = 0}}, {2, {.binding = 1}}, {3, {.binding = 2}}};
    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::Hlsl5}) {
        EXPECT_EQ(codeFor(package, target).blocks, expected) << Package::targetName(target);
    }
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::MslMacos), "[[buffer(1)]]")) << vertexOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(fragmentOf(package, Package::Target::MslMacos), "[[buffer(1)]]")) << fragmentOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(fragmentOf(package, Package::Target::MslMacos), "[[buffer(2)]]")) << fragmentOf(package, Package::Target::MslMacos);
    EXPECT_TRUE(contains(vertexOf(package, Package::Target::Hlsl5), "register(b1)")) << vertexOf(package, Package::Target::Hlsl5);
    EXPECT_TRUE(contains(fragmentOf(package, Package::Target::Hlsl5), "register(b1)")) << fragmentOf(package, Package::Target::Hlsl5);
    EXPECT_EQ(codeFor(package, Package::Target::Spirv).blocks, (Bindings{{0, {.set = 0, .binding = 0}}, {2, {.set = 0, .binding = 2}}, {3, {.set = 0, .binding = 3}}}));
}

// The index of an instance is defined only for draws that start at the instance 0, so the GLSL reads it alone, without a base that a renderer or an extension would have to give.
// GLSL ES 3.00 lacks functions that every other target has, and a driver of WebGL2 would be the first to say so.
TEST_F(TargetTest, GlslEsReportsTheFunctionsThatItsVersionLacks) {
    // clang-format off
    const auto withCode = [](std::string_view code) {
        return std::format(R"(@vs main_vs
void main() {{
    gl_Position = vec4(0.0);
}}
@end
@fs main_fs
layout(binding=0) uniform pack_params {{
    vec4 color;
}};
out vec4 frag_color;
void main() {{
{}
}}
@end
@program main main_vs main_fs
)", code);
    };
    // clang-format on
    const std::string packs = withCode("    frag_color = unpackUnorm4x8(packUnorm4x8(color) + 1u);");
    EXPECT_EQ(errors(packs), std::vector<std::string>{"shader.glsl:12:33: error: The target \"glsl300es\" cannot translate the fragment stage \"main_fs\", since GLSL ES 3.00 lacks the function \"packUnorm4x8\". Write the code without it, or keep it inside \"#ifdef HAYLEN_STORAGE_BUFFERS\", which this target compiles without."});
    EXPECT_TRUE(contains(fragmentOf(compile(packs, {.targets = {Package::Target::Glsl310es}}), Package::Target::Glsl310es), "packUnorm4x8"));

    const Package guarded = compile(withCode("#ifdef HAYLEN_STORAGE_BUFFERS\n    frag_color = unpackUnorm4x8(packUnorm4x8(color) + 1u);\n#else\n    frag_color = color;\n#endif"));
    EXPECT_FALSE(contains(fragmentOf(guarded, Package::Target::Glsl300es), "4x8"));
    EXPECT_TRUE(contains(fragmentOf(guarded, Package::Target::Glsl310es), "packUnorm4x8"));

    // A fused multiplication, which only GLSL ES 3.20 has, becomes its two operations.
    const std::string fused = fragmentOf(compile(withCode("    frag_color = fma(color, color, color);")), Package::Target::Glsl300es);
    EXPECT_FALSE(contains(fused, "fma")) << fused;
}

TEST_F(TargetTest, GlslReadsTheIndexOfAnInstanceWithoutABase) {
    const Package package = compile(kInstanceIndexSource);

    for (const Package::Target target : {Package::Target::Glsl430, Package::Target::Glsl300es, Package::Target::Glsl310es}) {
        const std::string vertex = vertexOf(package, target);
        EXPECT_TRUE(contains(vertex, "gl_InstanceID")) << vertex;
        EXPECT_FALSE(contains(vertex, "BaseInstance")) << vertex;
        EXPECT_FALSE(contains(vertex, "GL_ARB_shader_draw_parameters")) << vertex;
        EXPECT_EQ(TargetValidator::validateGlsl(vertex, fragmentOf(package, target)), "") << Package::targetName(target);
    }
}

// The source map writes the file and line of each instruction into SPIR-V and the line directives of Metal and HLSL, with the names of included files, and leaves them out without the option, as it leaves out the names of the SPIR-V.
TEST_F(TargetTest, TheSourceMapGivesEveryInstructionTheLineOfItsSource) {
    write("common/tint.glsl", "@block tint_block\nvec4 shade(vec4 color) {\n    return color * 0.5;\n}\n@end\n");
    const Compiler::Options options{.targets = {Package::Target::MslMacos, Package::Target::Hlsl5, Package::Target::Spirv}, .sourceMap = true};
    const std::string_view source = R"(@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@include common/tint.glsl
@fs main_fs
@include_block tint_block
out vec4 frag_color;
void main() {
    frag_color = shade(vec4(1.0));
}
@end
@program main main_vs main_fs
)";
    const Package mapped = compile(source, options);

    const std::optional<std::string> spirv = SpirvModule::disassemble(fragmentOf(mapped, Package::Target::Spirv));
    ASSERT_TRUE(spirv);
    EXPECT_TRUE(contains(*spirv, "OpString \"shader.glsl\"")) << *spirv;
    EXPECT_TRUE(contains(*spirv, "OpString \"common/tint.glsl\"")) << *spirv;
    EXPECT_TRUE(contains(*spirv, "OpLine")) << *spirv;
    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::Hlsl5}) {
        EXPECT_TRUE(contains(fragmentOf(mapped, target), "#line 12 \"shader.glsl\"")) << fragmentOf(mapped, target);
        EXPECT_TRUE(contains(fragmentOf(mapped, target), "#line 3 \"common/tint.glsl\"")) << fragmentOf(mapped, target);
    }

    Compiler::Options plain = options;
    plain.sourceMap = false;
    const Package unmapped = compile(source, plain);
    const std::optional<std::string> bare = SpirvModule::disassemble(fragmentOf(unmapped, Package::Target::Spirv));
    ASSERT_TRUE(bare);
    EXPECT_FALSE(contains(*bare, "OpLine")) << *bare;
    EXPECT_FALSE(contains(*bare, "OpName")) << *bare;
    for (const Package::Target target : {Package::Target::MslMacos, Package::Target::Hlsl5}) {
        EXPECT_FALSE(contains(fragmentOf(unmapped, target), "#line")) << fragmentOf(unmapped, target);
    }
}

// The engine writes a uniform block once with the offsets of the std140 layout, which the code of Metal and of HLSL must read at the same places: HLSL through the register and component that each member packs at, and Metal through the offsets of its structure, which the Metal compiler checks.
TEST_F(TargetTest, MetalAndHlslReadTheMembersOfABlockAtTheirStd140Offsets) {
    const Package package = compile(R"(@vs main_vs
layout(binding=0) uniform packing_params {
    float a;
    vec2 b;
    vec3 c;
    float d;
    int e;
    float f[2];
    vec2 g;
    ivec3 h;
    mat4 i;
    vec4 j;
};
void main() {
    gl_Position = vec4(a, b.x, c.x + d, float(e) + f[1] + g.y + float(h.z)) + i * j;
}
@end
@fs main_fs
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
@program main main_vs main_fs
)",
                                    {.targets = {Package::Target::MslMacos, Package::Target::Hlsl5}});

    const Package::Block& block = codeFor(package, Package::Target::Hlsl5).layout->blocks.at(0);
    const std::map<std::string, int> expected = {{"a", 0}, {"b", 8}, {"c", 16}, {"d", 28}, {"e", 32}, {"f", 48}, {"g", 80}, {"h", 96}, {"i", 112}, {"j", 176}};
    std::map<std::string, int> std140;
    for (const Package::Member& member : block.members) {
        std140[member.name] = member.offset;
    }
    EXPECT_EQ(std140, expected);

    const std::string hlsl = vertexOf(package, Package::Target::Hlsl5);
    std::map<std::string, int> registers;
    const std::regex packing(R"((\w+)(?:\[\d+\])? : packoffset\(c(\d+)(?:\.([xyzw]))?\))");
    for (std::sregex_iterator match(hlsl.begin(), hlsl.end(), packing); match != std::sregex_iterator(); ++match) {
        const std::string name = (*match)[1].str();
        const std::string component = (*match)[3].str();
        const int lane = component.empty() ? 0 : static_cast<int>(std::string_view("xyzw").find(component[0]));
        registers[name.substr(name.rfind('_') + 1)] = std::stoi((*match)[2].str()) * 16 + lane * 4;
    }
    EXPECT_EQ(registers, expected) << hlsl;

    if (TargetValidator::canValidateMetal()) {
        std::string checked = vertexOf(package, Package::Target::MslMacos);
        for (const auto& [name, offset] : expected) {
            checked += std::format("static_assert(__builtin_offsetof(packing_params, {}) == {}, \"The member {} is not at {}.\");\n", name, offset, name, offset);
        }
        EXPECT_EQ(TargetValidator::validateMetal({checked}, Package::Target::MslMacos), "") << checked;
    }
}

} // namespace haylen::shaderc::test
