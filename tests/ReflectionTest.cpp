#include <algorithm>
#include <array>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "support/CompilerFixture.hpp"

namespace haylen::shaderc::test {

class ReflectionTest : public CompilerFixture {
  protected:
    // A program whose fragment stage holds the declarations a test gives and writes one color.
    static std::string withFragment(std::string_view declarations, std::string_view body = "frag_color = vec4(1.0);") {
        return std::string("@vs main_vs\nvoid main() {\n    gl_Position = vec4(0.0);\n}\n@end\n@fs main_fs\n") + std::string(declarations) + "\nout vec4 frag_color;\nvoid main() {\n    " + std::string(body) + "\n}\n@end\n@program main main_vs main_fs\n";
    }

    static const Package::Code& codeFor(const Package::Program& program, Package::Target target) {
        return *std::ranges::find(program.targets, target, &Package::Code::target);
    }
};

TEST_F(ReflectionTest, LaysOutUniformBlocksWithStd140) {
    const Package package = compile(withFragment(R"(layout(binding=3) uniform params {
    float a;
    vec2 b;
    vec3 c;
    float d;
    vec4 e;
    mat4 f;
    float g[3];
    vec2 h;
};)"));

    ASSERT_EQ(package.programs[0].targets.front().layout->blocks.size(), 1U);
    const Package::Block& block = package.programs[0].targets.front().layout->blocks[0];
    EXPECT_EQ(block.name, "params");
    EXPECT_EQ(block.stages, Package::stageBit(Package::Stage::Fragment));
    EXPECT_EQ(block.slot, 3);
    EXPECT_EQ(block.size, 176);
    const std::vector<std::string> names = {"a", "b", "c", "d", "e", "f", "g", "h"};
    const std::vector<std::string> types = {"float", "vec2", "vec3", "float", "vec4", "mat4", "float", "vec2"};
    const std::vector<int> offsets = {0, 8, 16, 28, 32, 48, 112, 160};
    const std::vector<int> counts = {1, 1, 1, 1, 1, 1, 3, 1};
    const std::vector<int> strides = {0, 0, 0, 0, 0, 0, 16, 0};
    ASSERT_EQ(block.members.size(), names.size());
    for (std::size_t index = 0; index < names.size(); ++index) {
        EXPECT_EQ(block.members[index].name, names[index]);
        EXPECT_EQ(block.members[index].type, types[index]);
        EXPECT_EQ(block.members[index].offset, offsets[index]) << names[index];
        EXPECT_EQ(block.members[index].count, counts[index]) << names[index];
        EXPECT_EQ(block.members[index].stride, strides[index]) << names[index];
    }
}

// A stage reads a member only where the value reaches an output, so a member that only a field of a structure takes, which nothing reads, counts as unread, as does every member of a block that the stage declares and never touches.
TEST_F(ReflectionTest, MarksTheMembersThatAStageReads) {
    const std::string declarations = R"(layout(binding=1) uniform params {
    vec4 shown;
    vec4 unused;
    vec4 dropped;
};
layout(binding=2) uniform untouched {
    vec4 nothing;
};
struct Pair {
    vec4 first;
    vec4 second;
};)";
    const Package package = compile(withFragment(declarations, "Pair pair;\n    pair.first = shown;\n    pair.second = dropped;\n    frag_color = pair.first;"));

    const Package::Layout& layout = *package.programs[0].targets.front().layout;
    ASSERT_EQ(layout.blocks.size(), 2U);
    const Package::Block& params = layout.blocks[0];
    ASSERT_EQ(params.members.size(), 3U);
    EXPECT_TRUE(params.members[0].read);
    EXPECT_FALSE(params.members[1].read);
    EXPECT_FALSE(params.members[2].read);
    ASSERT_EQ(layout.blocks[1].members.size(), 1U);
    EXPECT_FALSE(layout.blocks[1].members[0].read);
}

// A value reaches an output through the functions that take it, the variables of the whole stage, the parameters that a function writes, the index of an array and every branch that decides whether a store or the end of the invocation runs, and a component of a vector that nothing reads keeps its member out.
TEST_F(ReflectionTest, FollowsTheMembersThroughFunctionsBranchesAndIndices) {
    const std::string declarations = R"(layout(binding=1) uniform params {
    vec4 argument;
    vec4 unread_argument;
    float written;
    float overwritten;
    float discards;
    float early;
    int place;
    vec4 colors[4];
    int turns;
    float selects;
    float component;
    float unread_component;
    float global_value;
    float unread_global;
};
float shared_value;
float unread_shared;
struct Surface {
    vec3 color;
    float unread;
};
vec3 pick(vec4 kept, vec4 ignored) {
    return kept.xyz;
}
void shade(inout Surface surface, float strength) {
    if (strength > 1.0) {
        surface.unread = unread_argument.x;
        return;
    }
    surface.color *= 2.0;
}
void store() {
    shared_value = global_value;
    unread_shared = unread_global;
})";
    const std::string body = R"(if (discards > 0.5) {
        discard;
    }
    Surface surface;
    surface.color = pick(argument, unread_argument) + written;
    surface.unread = overwritten;
    shade(surface, early);
    for (int turn = 0; turn < turns; ++turn) {
        surface.color += colors[place].rgb;
    }
    vec2 pair = vec2(component, unread_component);
    store();
    frag_color = vec4(surface.color * pair.x, selects > 0.0 ? shared_value : 1.0);)";
    const Package package = compile(withFragment(declarations, body));

    ASSERT_EQ(package.programs[0].targets.front().layout->blocks.size(), 1U);
    const Package::Block& params = package.programs[0].targets.front().layout->blocks[0];
    const std::set<std::string> unread = {"unread_argument", "overwritten", "unread_component", "unread_global"};
    for (const Package::Member& member : params.members) {
        EXPECT_EQ(member.read, !unread.contains(member.name)) << member.name;
    }
}

// A function that several calls run gives the values of the calls whose results the stage needs, so the arguments of a call that nothing reads stay out.
TEST_F(ReflectionTest, LeavesOutTheArgumentsOfCallsThatNothingReads) {
    const std::string declarations = R"(layout(binding=1) uniform params {
    float shown;
    float hidden;
    float chosen;
    float skipped;
};
void scale(inout float value, float factor) {
    value *= factor;
})";
    const std::string body = R"(float seen = 1.0;
    float unseen = 1.0;
    scale(seen, shown);
    scale(unseen, hidden);
    switch (int(chosen)) {
    case 0:
        seen += 1.0;
        break;
    default:
        unseen += skipped;
        break;
    }
    frag_color = vec4(seen);)";
    const Package package = compile(withFragment(declarations, body));

    const std::vector<Package::Member>& members = package.programs[0].targets.front().layout->blocks[0].members;
    ASSERT_EQ(members.size(), 4U);
    EXPECT_TRUE(members[0].read);
    EXPECT_FALSE(members[1].read);
    EXPECT_TRUE(members[2].read);
    EXPECT_FALSE(members[3].read);
}

// Storage buffers take the std430 layout, whose arrays of scalars pack without the padding of std140, and the array without a size that ends a buffer is left out of its size.
TEST_F(ReflectionTest, LaysOutStorageBuffersWithStd430) {
    const std::string declarations = R"(#ifdef HAYLEN_STORAGE_BUFFERS
layout(binding=5) readonly buffer lights {
    uvec4 header;
    float weights[3];
    vec3 direction;
    vec4 colors[];
};
#endif)";
    const std::string body = "frag_color = vec4(1.0);\n#ifdef HAYLEN_STORAGE_BUFFERS\n    frag_color = colors[header.x] * weights[1] + vec4(direction, 0.0);\n#endif";
    const Package package = compile(withFragment(declarations, body));

    for (const Package::Code& code : package.programs[0].targets) {
        if (code.target == Package::Target::Glsl300es) {
            EXPECT_TRUE(code.layout->storageBuffers.empty());
            continue;
        }
        ASSERT_EQ(code.layout->storageBuffers.size(), 1U) << Package::targetName(code.target);
        const Package::StorageBuffer& buffer = code.layout->storageBuffers[0];
        EXPECT_EQ(buffer.name, "lights");
        EXPECT_EQ(buffer.stage, Package::Stage::Fragment);
        EXPECT_EQ(buffer.slot, 5);
        EXPECT_EQ(buffer.size, 48);
        EXPECT_EQ(buffer.stride, 16);
        const std::vector<std::string> names = {"header", "weights", "direction", "colors"};
        const std::vector<std::string> types = {"uvec4", "float", "vec3", "vec4"};
        const std::vector<int> offsets = {0, 16, 32, 48};
        const std::vector<int> counts = {1, 3, 1, 0};
        const std::vector<int> strides = {0, 4, 0, 16};
        ASSERT_EQ(buffer.members.size(), names.size());
        for (std::size_t index = 0; index < names.size(); ++index) {
            EXPECT_EQ(buffer.members[index].name, names[index]);
            EXPECT_EQ(buffer.members[index].type, types[index]);
            EXPECT_EQ(buffer.members[index].offset, offsets[index]) << names[index];
            EXPECT_EQ(buffer.members[index].count, counts[index]) << names[index];
            EXPECT_EQ(buffer.members[index].stride, strides[index]) << names[index];
        }
    }
}

TEST_F(ReflectionTest, ReportsStorageBuffersThatStagesCannotRead) {
    const std::string declarations = R"(struct Light { vec4 color; };
layout(binding=0) buffer written { vec4 values[]; };
layout(binding=8) readonly buffer far { vec4 more[]; };
layout(binding=1) readonly buffer nested { Light lights[]; };)";
    const std::vector<std::string> found = errors(withFragment(declarations), {.targets = {Package::Target::Wgsl}});

    const std::vector<std::string> expected = {
        "shader.glsl:8:8: error: The storage buffer \"written\" is not \"readonly\", but vertex and fragment stages only read storage buffers. Declare it as \"readonly buffer written\".",
        "shader.glsl:9:8: error: The storage buffer \"far\" binds to 8, but storage buffers bind from 0 to 7.",
        "shader.glsl:10:50: error: The member \"lights\" of the storage buffer \"nested\" is a \"Light\", but members are \"float\", \"vec2\", \"vec3\", \"vec4\", \"int\", \"ivec2\", \"ivec3\", \"ivec4\", \"uint\", \"uvec2\", \"uvec3\", \"uvec4\" or \"mat4\".",
    };
    EXPECT_EQ(found, expected);
}

// Metal hands a stage no length of a buffer, so a stage that asks for the length of the array of a storage buffer fails on every target.
TEST_F(ReflectionTest, ReportsTheLengthOfTheArrayOfAStorageBuffer) {
    const std::vector<std::string> found = errors(withFragment("layout(binding=0) readonly buffer values_buffer { vec4 values[]; };", "frag_color = values[values.length() - 1];"), {.targets = {Package::Target::Spirv}});

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:6:1: error: The fragment stage \"main_fs\" reads the length of the array of a storage buffer, which Metal cannot hand a stage. Pass the number of its elements in the buffer or in a uniform block."});
}

TEST_F(ReflectionTest, RoundsBlockSizesToWholeVectors) {
    const Package package = compile(withFragment("layout(binding=0) uniform small { float value; };\nlayout(binding=1) uniform counts { int first; ivec3 rest; };"));

    ASSERT_EQ(package.programs[0].targets.front().layout->blocks.size(), 2U);
    EXPECT_EQ(package.programs[0].targets.front().layout->blocks[0].size, 16);
    EXPECT_EQ(package.programs[0].targets.front().layout->blocks[1].size, 32);
    EXPECT_EQ(package.programs[0].targets.front().layout->blocks[1].members[1].offset, 16);
}

TEST_F(ReflectionTest, ReportsMembersOfUnsupportedTypes) {
    const std::vector<std::string> found = errors(withFragment(R"(struct Light { vec4 color; };
layout(binding=0) uniform params {
    mat3 rotation;
    uint count;
    Light light;
};)"));

    const std::vector<std::string> expected = {
        "shader.glsl:9:10: error: The member \"rotation\" of the uniform block \"params\" is a \"mat3\", but members are \"float\", \"vec2\", \"vec3\", \"vec4\", \"int\", \"ivec2\", \"ivec3\", \"ivec4\" or \"mat4\".",
        "shader.glsl:10:10: error: The member \"count\" of the uniform block \"params\" is a \"uint\", but members are \"float\", \"vec2\", \"vec3\", \"vec4\", \"int\", \"ivec2\", \"ivec3\", \"ivec4\" or \"mat4\".",
        "shader.glsl:11:11: error: The member \"light\" of the uniform block \"params\" is a \"Light\", but members are \"float\", \"vec2\", \"vec3\", \"vec4\", \"int\", \"ivec2\", \"ivec3\", \"ivec4\" or \"mat4\".",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(ReflectionTest, ReflectsTexturesWithTheirTypes) {
    const Package package = compile(withFragment(R"(layout(binding=0) uniform texture2D flat_texture;
layout(binding=1) uniform texture2DArray layered_texture;
layout(binding=2) uniform texture3D volume_texture;
layout(binding=3) uniform textureCube sky_texture;
layout(binding=4) uniform textureCubeArray probe_texture;
layout(binding=5) uniform utextureCubeArray index_texture;)"));

    const std::vector<Package::Texture>& textures = package.programs[0].targets.front().layout->textures;
    ASSERT_EQ(textures.size(), 6U);
    EXPECT_EQ(textures[0].type, Package::TextureType::Texture2D);
    EXPECT_EQ(textures[1].type, Package::TextureType::Texture2DArray);
    EXPECT_EQ(textures[2].type, Package::TextureType::Texture3D);
    EXPECT_EQ(textures[3].type, Package::TextureType::Cube);
    EXPECT_EQ(textures[3].name, "sky_texture");
    EXPECT_EQ(textures[3].stage, Package::Stage::Fragment);
    EXPECT_EQ(textures[3].slot, 3);
    EXPECT_EQ(textures[4].type, Package::TextureType::CubeArray);
    EXPECT_EQ(textures[4].sampleType, Package::SampleType::Float);
    EXPECT_EQ(textures[5].type, Package::TextureType::CubeArray);
    EXPECT_EQ(textures[5].sampleType, Package::SampleType::Uint);
    EXPECT_EQ(Package::textureTypeName(textures[4].type), "cube_array");
}

TEST_F(ReflectionTest, ReflectsMultisampledTexturesAsUnfilterable) {
    const Package package = compile(withFragment(R"(layout(binding=0) uniform texture2DMS color_samples;
layout(binding=1) uniform utexture2DMS index_samples;)"));

    const std::vector<Package::Texture>& textures = package.programs[0].targets.front().layout->textures;
    ASSERT_EQ(textures.size(), 2U);
    EXPECT_EQ(textures[0].type, Package::TextureType::Texture2DMultisample);
    EXPECT_EQ(textures[0].sampleType, Package::SampleType::UnfilterableFloat);
    EXPECT_EQ(textures[1].type, Package::TextureType::Texture2DMultisample);
    EXPECT_EQ(textures[1].sampleType, Package::SampleType::Uint);
    EXPECT_EQ(Package::textureTypeName(textures[0].type), "2d_multisample");
}

TEST_F(ReflectionTest, ReportsDeclarationsTheLanguageDoesNotSupport) {
    const std::vector<std::string> found = errors(withFragment(R"(layout(binding=0) uniform texture2DMSArray multisampled_texture;
layout(binding=1) uniform sampler2D combined_texture;
layout(binding=2, rgba8) uniform image2D storage_image;
layout(binding=3) buffer storage { vec4 values[]; };
layout(binding=4) uniform texture2D textures[2];
layout(push_constant) uniform constants { vec4 value; };
layout(set=1, binding=5) uniform texture2D other_set;)"));

    const std::vector<std::string> expected = {
        "shader.glsl:8:37: error: The combined texture sampler \"combined_texture\" is not part of the language. Declare a texture and a sampler apart and combine them where the stage samples, such as \"texture(sampler2D(color_texture, color_sampler), uv)\".", "shader.glsl:11:37: error: Arrays of textures, samplers, storage images or tile inputs such as \"textures\" are not supported. Declare each one apart.", "shader.glsl:12:8: error: Push constants such as \"constants\" are not supported. Declare a uniform block with a binding instead.", "shader.glsl:13:44: error: The language has no descriptor sets, so \"other_set\" cannot take \"set\". Remove it from its layout.", "shader.glsl:10:8: error: The storage buffer \"storage\" is not \"readonly\", but vertex and fragment stages only read storage buffers. Declare it as \"readonly buffer storage\".", "shader.glsl:7:44: error: The texture \"multisampled_texture\" is a \"texture2DMSArray\", but textures are \"texture2D\", \"texture2DArray\", \"texture3D\", \"textureCube\", \"textureCubeArray\" or \"texture2DMS\", with \"i\" or \"u\" in front for integers.", "shader.glsl:9:42: error: The fragment stage \"main_fs\" declares the storage image \"storage_image\", but only compute stages write storage images.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(ReflectionTest, ReflectsSamplersAndThePairsTheStagesSampleWith) {
    const Package package = compile(R"(@vs main_vs
layout(binding=4) uniform texture2D height_texture;
layout(binding=2) uniform sampler height_sampler;
void main() {
    gl_Position = vec4(textureLod(sampler2D(height_texture, height_sampler), vec2(0.5), 0.0).x);
}
@end
@fs main_fs
layout(binding=0) uniform texture2D color_texture;
layout(binding=1) uniform texture2D unused_texture;
layout(binding=0) uniform sampler color_sampler;
layout(binding=1) uniform sampler point_sampler;
out vec4 frag_color;
void main() {
    frag_color = texture(sampler2D(color_texture, point_sampler), vec2(0.5)) + texture(sampler2D(color_texture, color_sampler), vec2(0.5));
}
@end
@program main main_vs main_fs
)");

    const Package::Layout& layout = *package.programs[0].targets.front().layout;
    ASSERT_EQ(layout.textures.size(), 3U);
    EXPECT_EQ(layout.textures[2].name, "height_texture");
    EXPECT_EQ(layout.textures[2].stage, Package::Stage::Vertex);
    ASSERT_EQ(layout.samplers.size(), 3U);
    EXPECT_EQ(layout.samplers[0].name, "color_sampler");
    EXPECT_EQ(layout.samplers[2].stage, Package::Stage::Vertex);

    ASSERT_EQ(layout.pairs.size(), 3U);
    EXPECT_EQ(layout.pairs[0].stage, Package::Stage::Vertex);
    EXPECT_EQ(layout.pairs[0].texture, 4);
    EXPECT_EQ(layout.pairs[0].sampler, 2);
    EXPECT_EQ(layout.pairs[0].name, "height_texture_height_sampler");
    EXPECT_EQ(layout.pairs[1].name, "color_texture_color_sampler");
    EXPECT_EQ(layout.pairs[2].name, "color_texture_point_sampler");
    EXPECT_EQ(layout.pairs[2].sampler, 1);
}

TEST_F(ReflectionTest, NumbersVertexInputsInDeclarationOrder) {
    const Package package = compile(R"(@vs main_vs
in vec2 corner;
layout(location=1) in vec4 fixed_color;
in float rotation;
in ivec2 cell;
in uvec4 flags;
void main() {
    gl_Position = vec4(corner, rotation, float(cell.x + int(flags.x))) * fixed_color;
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

    const std::vector<Package::Attribute>& attributes = package.programs[0].targets.front().layout->attributes;
    ASSERT_EQ(attributes.size(), 5U);
    const std::vector<std::string> names = {"corner", "fixed_color", "rotation", "cell", "flags"};
    const std::vector<std::string> types = {"vec2", "vec4", "float", "ivec2", "uvec4"};
    for (std::size_t index = 0; index < names.size(); ++index) {
        EXPECT_EQ(attributes[index].location, static_cast<int>(index));
        EXPECT_EQ(attributes[index].name, names[index]);
        EXPECT_EQ(attributes[index].type, types[index]);
    }
}

TEST_F(ReflectionTest, GivesFragmentInputsTheLocationsOfTheVertexOutputs) {
    const Package package = compile(R"(@vs main_vs
out vec2 uv;
out vec4 tint;
out float fade;
void main() {
    uv = vec2(0.0);
    tint = vec4(1.0);
    fade = 1.0;
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
in float fade;
in vec2 uv;
in vec4 tint;
out vec4 frag_color;
void main() {
    frag_color = tint * fade + vec4(uv, 0.0, 0.0);
}
@end
@program main main_vs main_fs
)",
                                    {.targets = {Package::Target::Glsl430}});

    const std::string fragment = package.sources[static_cast<std::size_t>(package.programs[0].targets[0].fragment.source)].code.read();
    EXPECT_NE(fragment.find("layout(location = 2) in float fade;"), std::string::npos) << fragment;
    EXPECT_NE(fragment.find("layout(location = 0) in vec2 uv;"), std::string::npos) << fragment;
    EXPECT_NE(fragment.find("layout(location = 1) in vec4 tint;"), std::string::npos) << fragment;
}

TEST_F(ReflectionTest, ReportsFragmentInputsWithoutVertexOutputs) {
    const std::vector<std::string> found = errors(R"(@vs main_vs
out vec2 uv;
out vec3 normal;
layout(location=4) out vec4 tint;
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
in vec2 missing;
in vec2 normal;
layout(location=2) in vec4 tint;
out vec4 frag_color;
void main() {
    frag_color = vec4(1.0);
}
@end
@program main main_vs main_fs
)");

    const std::vector<std::string> expected = {
        "shader.glsl:10:9: error: The fragment input \"missing\" has no vertex output with the same name.",
        "shader.glsl:11:9: error: The fragment input \"normal\" is a \"vec2\", but the vertex output with the same name is a \"vec3\".",
        "shader.glsl:12:28: error: The fragment input \"tint\" is at location 2, but the vertex output with the same name is at location 4.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(ReflectionTest, CountsTheColorOutputs) {
    const Package single = compile(withFragment(""));
    const Package several = compile("@vs main_vs\nvoid main() {\n    gl_Position = vec4(0.0);\n}\n@end\n@fs main_fs\nlayout(location=0) out vec4 color;\nlayout(location=3) out vec4 info;\nvoid main() {\n    color = vec4(1.0);\n    info = vec4(0.0);\n}\n@end\n@program main main_vs main_fs\n");

    EXPECT_EQ(single.programs[0].targets.front().layout->outputs, 1);
    EXPECT_EQ(several.programs[0].targets.front().layout->outputs, 4);
}

// OpenGL ES 3.0 and WebGL2 guarantee 4 draw buffers, so a color output past location 3 fails, whether its own location or the place it takes after the others puts it there.
TEST_F(ReflectionTest, ReportsColorOutputsPastTheFourthTarget) {
    const std::vector<std::string> found = errors("@vs main_vs\nvoid main() {\n    gl_Position = vec4(0.0);\n}\n@end\n@fs main_fs\nlayout(location=3) out vec4 info;\nlayout(location=4) out vec4 extra;\nout vec4 color[4];\nvoid main() {\n    info = vec4(0.0);\n    extra = vec4(0.0);\n    color[0] = vec4(1.0);\n}\n@end\n@program main main_vs main_fs\n");

    const std::vector<std::string> expected = {
        "shader.glsl:8:29: error: The program \"main\" writes the color output \"extra\" up to location 4 of its fragment stage \"main_fs\", but a program writes at most 4 colors, at the locations 0 to 3, which OpenGL ES 3.0 and WebGL2 guarantee every device.",
        "shader.glsl:9:10: error: The program \"main\" writes the color output \"color\" up to location 8 of its fragment stage \"main_fs\", but a program writes at most 4 colors, at the locations 0 to 3, which OpenGL ES 3.0 and WebGL2 guarantee every device.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(ReflectionTest, ReportsResourcesWithoutBindings) {
    const std::vector<std::string> found = errors(withFragment("uniform texture2D loose_texture;"));

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:7:19: error: Sampler/texture/image requires layout(binding=X) (\"binding\")."});
}

TEST_F(ReflectionTest, ReportsBindingsOutOfRangeOrTaken) {
    const std::vector<std::string> found = errors(R"(@vs main_vs
layout(binding=1) uniform vertex_params { vec4 offset; };
layout(binding=2) uniform texture2D height_texture;
void main() {
    gl_Position = offset;
}
@end
@fs main_fs
layout(binding=8) uniform far { vec4 value_far; };
layout(binding=1) uniform fragment_params { vec4 tint; };
layout(binding=32) uniform texture2D far_texture;
layout(binding=2) uniform texture2D color_texture;
layout(binding=12) uniform sampler far_sampler;
out vec4 frag_color;
void main() {
    frag_color = tint;
}
@end
@program main main_vs main_fs
)");

    const std::vector<std::string> expected = {
        "shader.glsl:9:8: error: The uniform block \"far\" binds to 8, but uniform blocks bind from 0 to 7.", "shader.glsl:11:38: error: The texture \"far_texture\" binds to 32, but textures bind from 0 to 31.", "shader.glsl:13:36: error: The sampler \"far_sampler\" binds to 12, but samplers bind from 0 to 11.", "shader.glsl:10:8: error: The uniform block \"fragment_params\" binds to 1, which the uniform block \"vertex_params\" of the vertex stage at line 2 of \"shader.glsl\" takes with another name or other members. Both stages read one block at a slot, so declare it the same way in both, such as in a \"@block\" that both include.", "shader.glsl:12:37: error: The texture \"color_texture\" binds to 2, which the texture \"height_texture\" at line 3 of \"shader.glsl\" already takes.",
    };
    EXPECT_EQ(found, expected);
}

// A block that both stages declare the same way at one slot is one block of the program, which both stages read, and the program reads each member that either stage reads.
TEST_F(ReflectionTest, ReflectsABlockThatBothStagesReadOnce) {
    const Package package = compile(R"(@block frame_block
layout(binding=1) uniform frame {
    mat4 view_projection;
    vec4 tint;
    vec4 unused;
};
@end
@vs main_vs
@include_block frame_block
in vec2 corner;
void main() {
    gl_Position = view_projection * vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
@include_block frame_block
out vec4 frag_color;
void main() {
    frag_color = tint;
}
@end
@program main main_vs main_fs
)");

    for (const Package::Code& code : package.programs[0].targets) {
        ASSERT_EQ(code.layout->blocks.size(), 1U) << Package::targetName(code.target);
        const Package::Block& block = code.layout->blocks[0];
        EXPECT_EQ(block.stages, Package::stageBit(Package::Stage::Vertex) | Package::stageBit(Package::Stage::Fragment));
        EXPECT_EQ(block.slot, 1);
        ASSERT_EQ(block.members.size(), 3U);
        EXPECT_TRUE(block.members[0].read);
        EXPECT_TRUE(block.members[1].read);
        EXPECT_FALSE(block.members[2].read);
    }
}

TEST_F(ReflectionTest, ReportsBlocksOfBothStagesAtOneSlotWithOtherMembers) {
    const std::vector<std::string> found = errors(R"(@vs main_vs
layout(binding=1) uniform frame { vec4 offset; };
void main() {
    gl_Position = offset;
}
@end
@fs main_fs
layout(binding=1) uniform frame { vec4 tint; };
out vec4 frag_color;
void main() {
    frag_color = tint;
}
@end
@program main main_vs main_fs
)");

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:8:8: error: The uniform block \"frame\" binds to 1, which the uniform block \"frame\" of the vertex stage at line 2 of \"shader.glsl\" takes with another name or other members. Both stages read one block at a slot, so declare it the same way in both, such as in a \"@block\" that both include."});
}

TEST_F(ReflectionTest, ReflectsTheWorkgroupsStorageBuffersAndImagesOfComputeStages) {
    const Package package = compile(R"(@cs fill_cs
layout(local_size_x = 16, local_size_y = 4) in;
layout(binding=3) readonly buffer sources_buffer { vec4 sources[]; };
layout(binding=1) writeonly buffer results_buffer { vec4 results[]; };
layout(binding=0) buffer counts_buffer { uint counts[]; };
layout(binding=4, rgba16f) uniform writeonly image2DArray layers_image;
layout(binding=2, r32i) uniform iimage3D volume_image;
void main() {
    uint index = gl_GlobalInvocationID.x;
    results[index] = sources[index];
    atomicAdd(counts[0], 1u);
    imageStore(layers_image, ivec3(gl_GlobalInvocationID), sources[index]);
    imageStore(volume_image, ivec3(gl_GlobalInvocationID), imageLoad(volume_image, ivec3(0)) + ivec4(1));
}
@end
@program fill fill_cs
)");

    ASSERT_EQ(package.programs.size(), 1U);
    const Package::Layout& layout = *codeFor(package.programs[0], Package::Target::Spirv).layout;
    EXPECT_EQ(layout.workgroupSize, (std::array<int, 3>{16, 4, 1}));
    EXPECT_TRUE(layout.attributes.empty());
    EXPECT_EQ(layout.outputs, 0);

    ASSERT_EQ(layout.storageBuffers.size(), 3U);
    const std::vector<std::string> names = {"counts_buffer", "results_buffer", "sources_buffer"};
    const std::vector<Package::Access> accesses = {Package::Access::ReadWrite, Package::Access::Write, Package::Access::Read};
    for (std::size_t index = 0; index < names.size(); ++index) {
        EXPECT_EQ(layout.storageBuffers[index].name, names[index]);
        EXPECT_EQ(layout.storageBuffers[index].stage, Package::Stage::Compute);
        EXPECT_EQ(layout.storageBuffers[index].access, accesses[index]) << names[index];
    }

    ASSERT_EQ(layout.images.size(), 2U);
    EXPECT_EQ(layout.images[0].name, "volume_image");
    EXPECT_EQ(layout.images[0].slot, 2);
    EXPECT_EQ(layout.images[0].type, Package::TextureType::Texture3D);
    EXPECT_EQ(layout.images[0].format, Package::ImageFormat::R32i);
    EXPECT_EQ(layout.images[0].access, Package::Access::ReadWrite);
    EXPECT_EQ(layout.images[1].name, "layers_image");
    EXPECT_EQ(layout.images[1].slot, 4);
    EXPECT_EQ(layout.images[1].type, Package::TextureType::Texture2DArray);
    EXPECT_EQ(layout.images[1].format, Package::ImageFormat::Rgba16f);
    EXPECT_EQ(layout.images[1].access, Package::Access::Write);
}

TEST_F(ReflectionTest, ReportsTileInputsTheLanguageDoesNotSupport) {
    const std::vector<std::string> found = errors(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@requires tileread
layout(input_attachment_index=4, binding=0) uniform subpassInput far_attachment;
layout(input_attachment_index=0, binding=4) uniform subpassInput far_slot;
layout(input_attachment_index=0, binding=1) uniform subpassInput first;
layout(input_attachment_index=1, binding=1) uniform subpassInput again;
layout(input_attachment_index=1, binding=2) uniform subpassInput several[2];
out vec4 frag_color;
void main() {
    frag_color = subpassLoad(first);
}
@end
@program main main_vs main_fs
)",
                                                  {.targets = {Package::Target::Spirv}});

    const std::vector<std::string> expected = {
        "shader.glsl:12:66: error: Arrays of textures, samplers, storage images or tile inputs such as \"several\" are not supported. Declare each one apart.",
        "shader.glsl:8:66: error: The tile input \"far_attachment\" reads the color attachment 4, but a pass has the color attachments 0 to 3.",
        "shader.glsl:9:66: error: The tile input \"far_slot\" binds to 4, but tile inputs bind from 0 to 3.",
        "shader.glsl:11:66: error: The tile input \"again\" binds to 1, which the tile input \"first\" at line 10 of \"shader.glsl\" already takes.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(ReflectionTest, GivesComputeStagesWithoutASizeWorkgroupsOfOne) {
    const Package package = compile("@cs one_cs\nvoid main() {\n}\n@end\n@program one one_cs\n", {.targets = {Package::Target::Wgsl}});

    EXPECT_EQ(package.programs[0].targets[0].layout->workgroupSize, (std::array<int, 3>{1, 1, 1}));
}

TEST_F(ReflectionTest, ReportsStorageImagesTheLanguageDoesNotSupport) {
    const std::vector<std::string> found = errors(R"(@cs main_cs
layout(local_size_x = 8) in;
layout(binding=0, rgba8) uniform readonly image2D read_image;
layout(binding=1, rgba8) uniform image2D both_image;
layout(binding=2, rg16f) uniform writeonly image2D two_image;
layout(binding=3, rgba8) uniform writeonly imageCube cube_image;
layout(binding=8, r32f) uniform writeonly image2D far_image;
layout(binding=4, r32f) uniform writeonly image2D images[2];
layout(binding=1, r32ui) uniform uimage2D again_image;
void main() {
}
@end
@program main main_cs
)",
                                                  {.targets = {Package::Target::Spirv}});

    const std::vector<std::string> expected = {
        "shader.glsl:8:51: error: Arrays of textures, samplers, storage images or tile inputs such as \"images\" are not supported. Declare each one apart.", "shader.glsl:3:51: error: The storage image \"read_image\" is \"readonly\", but the compute stage \"main_cs\" reads images as textures. Declare a texture and a sampler and read it with \"texelFetch\", or make the image \"writeonly\".", "shader.glsl:4:42: error: The storage image \"both_image\" is read and written, which every graphics API allows only in the formats \"r32f\", \"r32ui\" or \"r32i\", not \"rgba8\". Declare it as \"writeonly\", or give it one of those formats.", "shader.glsl:5:52: error: The storage image \"two_image\" has the format \"rg16f\", but storage images take \"rgba32f\", \"rgba16f\", \"r32f\", \"rgba8\", \"rgba8_snorm\", \"rgba32ui\", \"rgba16ui\", \"rgba8ui\", \"r32ui\", \"rgba32i\", \"rgba16i\", \"rgba8i\" or \"r32i\" in their layout, such as \"layout(binding=0, rgba8) uniform writeonly image2D two_image;\".", "shader.glsl:6:54: error: The storage image \"cube_image\" is an \"imageCube\", but storage images are \"image2D\", \"image2DArray\" or \"image3D\", with \"i\" or \"u\" in front for integers.", "shader.glsl:7:51: error: The storage image \"far_image\" binds to 8, but storage images bind from 0 to 7.", "shader.glsl:9:43: error: The storage image \"again_image\" binds to 1, which the storage image \"both_image\" at line 4 of \"shader.glsl\" already takes.",
    };
    EXPECT_EQ(found, expected);
}

TEST_F(ReflectionTest, ReportsAtomicFunctionsOnStorageImages) {
    const std::vector<std::string> found = errors("@cs count_cs\nlayout(binding=0, r32ui) uniform uimage2D count_image;\nvoid main() {\n    imageAtomicAdd(count_image, ivec2(0), 1u);\n}\n@end\n@program count count_cs\n", {.targets = {Package::Target::Spirv}});

    EXPECT_EQ(found, std::vector<std::string>{"shader.glsl:1:1: error: The compute stage \"count_cs\" runs an atomic function on a storage image, which WebGPU has none of. Keep the values in a storage buffer and change them with the atomic functions of storage buffers."});
}

TEST_F(ReflectionTest, ReportsWorkgroupsPastTheLimitsOrFromSpecializationConstants) {
    const std::vector<std::string> wide = errors("@cs wide_cs\nlayout(local_size_x = 256) in;\nvoid main() {\n}\n@end\n@program wide wide_cs\n", {.targets = {Package::Target::Spirv}});
    const std::vector<std::string> many = errors("@cs many_cs\nlayout(local_size_x = 16, local_size_y = 16) in;\nvoid main() {\n}\n@end\n@program many many_cs\n", {.targets = {Package::Target::Spirv}});
    const std::vector<std::string> constant = errors("@cs constant_cs\nlayout(local_size_x_id = 0) in;\nvoid main() {\n}\n@end\n@program constant constant_cs\n", {.targets = {Package::Target::Spirv}});

    const std::string limits = "but a workgroup is at most 128 by 128 by 64 and runs at most 128 invocations, which OpenGL ES 3.1 and Vulkan guarantee every device.";
    EXPECT_EQ(wide, std::vector<std::string>{"shader.glsl:1:1: error: The compute stage \"wide_cs\" runs workgroups of 256 by 1 by 1, " + limits});
    EXPECT_EQ(many, std::vector<std::string>{"shader.glsl:1:1: error: The compute stage \"many_cs\" runs workgroups of 16 by 16 by 1, " + limits});
    EXPECT_EQ(constant, std::vector<std::string>{"shader.glsl:1:1: error: The compute stage \"constant_cs\" takes the size of its workgroups from a specialization constant, but the size is part of the package. Declare it with numbers, such as \"layout(local_size_x = 8, local_size_y = 8) in;\"."});
}

} // namespace haylen::shaderc::test
