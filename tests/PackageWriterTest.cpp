#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <zstd.h>

#include "ByteReader.hpp"
#include "ByteWriter.hpp"
#include "haylen/shaderc/PackageReader.hpp"
#include "haylen/shaderc/PackageWriter.hpp"
#include "support/CompilerFixture.hpp"

namespace haylen::shaderc::test {

class PackageWriterTest : public CompilerFixture {
  protected:
    static constexpr std::string_view kSource = R"(@vs main_vs
layout(binding=0) uniform vertex_params {
    mat4 view_projection;
    float premultiply;
};
in vec2 corner;
out vec2 uv;
void main() {
    uv = corner;
    gl_Position = view_projection * vec4(corner, 0.0, premultiply);
}
@end

@fs main_fs
@property tint color range=0,2 unit=nits group="Sprite tint"
layout(binding=0) uniform texture2D sprite_texture;
layout(binding=0) uniform sampler sprite_sampler;
#ifdef TINTED
layout(binding=1) uniform fragment_params {
    vec4 tint;
};
#endif
in vec2 uv;
out vec4 frag_color;
void main() {
    frag_color = texture(sampler2D(sprite_texture, sprite_sampler), uv);
#ifdef TINTED
    frag_color *= tint;
#endif
}
@end

@program sprite main_vs main_fs
@feature tinted TINTED
@variants sprite [tinted]
)";

    // The source with the variants of five features, each of which adds lines of its own to the fragment stage, so every variant has code of its own and the same reflection, and without the tint that only the variant of the feature "tinted" declares.
    static std::string makeVariedSource() {
        std::string source(kSource);
        source.replace(source.find("@variants sprite [tinted]"), 25, "");
        const std::string_view property = "@property tint color range=0,2 unit=nits group=\"Sprite tint\"\n";
        source.replace(source.find(property), property.size(), "");
        source += "@feature a A\n@feature b B\n@feature c C\n@feature d D\n@feature e E\n@variants sprite [a] [b] [c] [d] [e]\n";
        std::string added;
        for (const char feature : std::string_view("ABCDE")) {
            added += std::format("\n#ifdef {}\n", feature);
            added += std::format("frag_color.r += sin(uv.x * {}.0) * 0.001;\n", static_cast<int>(feature));
            added += "#endif";
        }
        const std::string fragment = "frag_color = texture(sampler2D(sprite_texture, sprite_sampler), uv);";
        source.replace(source.find(fragment), fragment.size(), fragment + added);
        return source;
    }

    // The counts of the dictionaries, the chunks, the reflections and the parts that they share that the index of a package holds.
    struct Tables {
        std::size_t dictionaries = 0;
        std::size_t chunks = 0;
        std::size_t blocks = 0;
        std::size_t attributeLists = 0;
        std::size_t blockLists = 0;
        std::size_t textureLists = 0;
        std::size_t layouts = 0;
    };

    // Passes the entries of a table of lists, whose items each hold the bytes of numbers and the names, and returns how many lists it holds.
    static std::size_t passLists(ByteReader& index, std::size_t numbers, std::size_t names) {
        const std::uint32_t lists = index.readWord();
        for (std::uint32_t list = 0; list < lists; ++list) {
            const std::uint8_t items = index.readByte();
            for (std::uint8_t item = 0; item < items; ++item) {
                for (std::size_t name = 0; name < names; ++name) {
                    static_cast<void>(index.readString());
                }
                static_cast<void>(index.readBytes(numbers));
            }
        }
        return lists;
    }

    static std::vector<std::uint8_t> readIndex(std::span<const std::uint8_t> bytes) {
        ByteReader header(bytes.subspan(12, 8));
        const std::uint32_t packed = header.readWord();
        std::vector<std::uint8_t> decoded(header.readWord());
        EXPECT_EQ(ZSTD_decompress(decoded.data(), decoded.size(), bytes.subspan(20, packed).data(), packed), decoded.size());
        return decoded;
    }

    // The package with another index in the place of its own.
    static std::vector<std::uint8_t> withIndex(std::span<const std::uint8_t> bytes, std::span<const std::uint8_t> index) {
        ByteReader header(bytes.subspan(12, 4));
        const std::uint32_t packed = header.readWord();
        std::vector<std::uint8_t> compressed(ZSTD_compressBound(index.size()));
        compressed.resize(ZSTD_compress(compressed.data(), compressed.size(), index.data(), index.size(), 1));
        ByteWriter changed;
        changed.writeBytes(bytes.first(12));
        changed.writeCount(compressed.size(), 4);
        changed.writeCount(index.size(), 4);
        changed.writeBytes(compressed);
        changed.writeBytes(bytes.subspan(std::size_t{20} + packed));
        return std::move(changed.getBytes());
    }

    static Tables readTables(std::span<const std::uint8_t> bytes) {
        const std::vector<std::uint8_t> decoded = readIndex(bytes);
        ByteReader index(decoded);
        static_cast<void>(index.readString());
        const std::uint8_t features = index.readByte();
        for (std::uint8_t feature = 0; feature < features; ++feature) {
            static_cast<void>(index.readString());
            const std::uint8_t defines = index.readByte();
            for (std::uint8_t define = 0; define < defines; ++define) {
                static_cast<void>(index.readString());
            }
            static_cast<void>(index.readString());
        }
        EXPECT_EQ(index.readByte(), 0) << "The source declares no switch.";

        const std::uint16_t properties = index.readShort();
        for (std::uint16_t property = 0; property < properties; ++property) {
            static_cast<void>(index.readString());
            const bool ranged = (index.readByte() & PackageWriter::kRangeFlag) != 0;
            static_cast<void>(index.readBytes(ranged ? 8 : 0));
            const std::uint8_t options = index.readByte();
            for (std::uint8_t option = 0; option < options; ++option) {
                static_cast<void>(index.readString());
            }
            static_cast<void>(index.readString());
            static_cast<void>(index.readString());
        }

        // The package of a source that is no material graph names no features of a graph.
        static_cast<void>(index.readLong());
        EXPECT_EQ(index.readByte(), 0);
        static_cast<void>(index.readBytes(index.readByte()));
        Tables tables{.dictionaries = index.readByte()};
        static_cast<void>(index.readBytes(tables.dictionaries * 12));
        tables.chunks = index.readWord();
        static_cast<void>(index.readBytes(tables.chunks * 13));
        const std::uint32_t sources = index.readWord();
        static_cast<void>(index.readBytes(sources * std::size_t{17}));
        tables.blocks = index.readWord();
        for (std::size_t block = 0; block < tables.blocks; ++block) {
            static_cast<void>(index.readString());
            static_cast<void>(index.readBytes(6));
            const std::uint16_t members = index.readShort();
            for (std::uint16_t member = 0; member < members; ++member) {
                static_cast<void>(index.readString());
                static_cast<void>(index.readString());
                static_cast<void>(index.readBytes(13));
            }
        }

        // These sources declare no storage buffers, and the location of an attribute comes before its names, so its list passes by hand.
        EXPECT_EQ(index.readWord(), 0U);
        tables.attributeLists = index.readWord();
        for (std::size_t list = 0; list < tables.attributeLists; ++list) {
            const std::uint8_t attributes = index.readByte();
            for (std::uint8_t attribute = 0; attribute < attributes; ++attribute) {
                static_cast<void>(index.readByte());
                static_cast<void>(index.readString());
                static_cast<void>(index.readString());
            }
        }
        tables.blockLists = passLists(index, 4, 0);
        EXPECT_EQ(passLists(index, 4, 0), 1U);
        tables.textureLists = passLists(index, 4, 1);
        EXPECT_EQ(passLists(index, 3, 1), 1U);
        EXPECT_EQ(passLists(index, 5, 1), 1U);
        EXPECT_EQ(passLists(index, 4, 1), 1U);
        EXPECT_EQ(index.readWord(), 1U);
        EXPECT_EQ(index.readByte(), 0);
        const std::uint32_t pairLists = index.readWord();
        for (std::uint32_t list = 0; list < pairLists; ++list) {
            const std::uint8_t pairs = index.readByte();
            for (std::uint8_t pair = 0; pair < pairs; ++pair) {
                static_cast<void>(index.readBytes(3));
                static_cast<void>(index.readString());
            }
        }
        tables.layouts = index.readWord();
        return tables;
    }

    static std::vector<std::uint8_t> readFile(const std::filesystem::path& path) {
        std::ifstream stream(path, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        return {text.begin(), text.end()};
    }
};

TEST_F(PackageWriterTest, StartsWithTheMagicAndTheVersion) {
    const std::vector<std::uint8_t> bytes = PackageWriter::write(compile(kSource));

    ASSERT_GE(bytes.size(), 20U);
    EXPECT_EQ(std::string(bytes.begin(), bytes.begin() + 8), "haylensh");
    EXPECT_EQ(bytes[8], Package::kVersion);
    EXPECT_EQ(bytes[9] | bytes[10] | bytes[11], 0);
}

TEST_F(PackageWriterTest, ReadsBackEveryProgramWithItsKeyReflectionAndCode) {
    const Package written = compile(kSource);
    const Package read = PackageReader::read(PackageWriter::write(written));

    EXPECT_EQ(read.name, "shader");
    ASSERT_EQ(read.features.size(), 1U);
    EXPECT_EQ(read.features[0].name, "tinted");
    EXPECT_EQ(read.features[0].defines, std::vector<std::string>{"TINTED"});
    EXPECT_EQ(read.features[0].constant, "");
    EXPECT_EQ(read.properties, written.properties);
    ASSERT_EQ(read.properties.size(), 1U);
    EXPECT_EQ(read.properties[0], (Package::Property{.name = "tint", .color = true, .range = Package::Property::Range{.minimum = 0.0F, .maximum = 2.0F}, .unit = "nits", .group = "Sprite tint"}));
    ASSERT_EQ(read.programs.size(), 2U);
    EXPECT_EQ(read.programs[0].name, "sprite");
    EXPECT_EQ(read.programs[0].key, 0U);
    EXPECT_EQ(read.programs[1].name, "sprite_tinted");
    EXPECT_EQ(read.programs[1].program, "sprite");
    EXPECT_EQ(read.programs[1].key, 1U);

    const Package::Layout& tinted = *read.programs[1].targets.front().layout;
    ASSERT_EQ(tinted.blocks.size(), 2U);
    EXPECT_EQ(tinted.blocks[0].name, "vertex_params");
    EXPECT_EQ(tinted.blocks[0].size, 80);
    ASSERT_EQ(tinted.blocks[0].members.size(), 2U);
    EXPECT_EQ(tinted.blocks[0].members[1].name, "premultiply");
    EXPECT_EQ(tinted.blocks[0].members[1].offset, 64);
    EXPECT_EQ(tinted.textures[0].name, "sprite_texture");
    EXPECT_EQ(tinted.samplers[0].type, Package::SamplerType::Filtering);
    EXPECT_EQ(tinted.pairs[0].name, "sprite_texture_sprite_sampler");
    EXPECT_EQ(tinted.outputs, 1);

    ASSERT_EQ(read.sources.size(), written.sources.size());
    for (std::size_t index = 0; index < read.sources.size(); ++index) {
        EXPECT_EQ(read.sources[index].target, written.sources[index].target);
        EXPECT_EQ(read.sources[index].code, written.sources[index].code);
    }
    for (std::size_t program = 0; program < read.programs.size(); ++program) {
        ASSERT_EQ(read.programs[program].targets.size(), written.programs[program].targets.size());
        for (std::size_t target = 0; target < read.programs[program].targets.size(); ++target) {
            const Package::Code& code = read.programs[program].targets[target];
            const Package::Code& expected = written.programs[program].targets[target];
            EXPECT_EQ(code.target, expected.target);
            EXPECT_EQ(code.vertex.source, expected.vertex.source);
            EXPECT_EQ(code.fragment.entry, expected.fragment.entry);
            EXPECT_EQ(code.vertex.profile, expected.vertex.profile);
            EXPECT_EQ(code.blocks, expected.blocks);
            EXPECT_EQ(code.textures, expected.textures);
            EXPECT_EQ(code.samplers, expected.samplers);
            EXPECT_EQ(code.blockNames, expected.blockNames);
        }
    }
}

TEST_F(PackageWriterTest, ReadsBackComputeProgramsWithTheirImagesWorkgroupsAndTargets) {
    const std::string source = std::string(kSource) + R"(@cs fill_cs
layout(local_size_x = 32, local_size_y = 2) in;
layout(binding=0) readonly buffer sources_buffer { vec4 sources[]; };
layout(binding=1) buffer counts_buffer { uint counts[]; };
layout(binding=3, rgba16f) uniform writeonly image2D target_image;
void main() {
    imageStore(target_image, ivec2(gl_GlobalInvocationID.xy), sources[gl_GlobalInvocationID.x]);
    atomicAdd(counts[0], 1u);
}
@end
@program fill fill_cs
)";
    const Package written = compile(source, {.targets = {Package::Target::Hlsl5, Package::Target::Glsl300es, Package::Target::Wgsl}});
    const Package read = PackageReader::read(PackageWriter::write(written));

    ASSERT_EQ(read.programs.size(), 3U);
    EXPECT_EQ(read.programs[0].kind, Package::Kind::Render);
    EXPECT_EQ(read.programs[0].targets.size(), 3U);
    const Package::Program& fill = read.programs[2];
    EXPECT_EQ(fill.name, "fill");
    EXPECT_EQ(fill.kind, Package::Kind::Compute);
    ASSERT_EQ(fill.targets.size(), 2U);
    EXPECT_EQ(fill.targets[0].target, Package::Target::Hlsl5);
    EXPECT_EQ(fill.targets[1].target, Package::Target::Wgsl);
    for (std::size_t target = 0; target < fill.targets.size(); ++target) {
        const Package::Code& code = fill.targets[target];
        const Package::Code& expected = written.programs[2].targets[target];
        EXPECT_EQ(code.layout->workgroupSize, (std::array<int, 3>{32, 2, 1}));
        ASSERT_EQ(code.layout->storageBuffers.size(), 2U);
        EXPECT_EQ(code.layout->storageBuffers[0].access, Package::Access::Read);
        EXPECT_EQ(code.layout->storageBuffers[1].access, Package::Access::ReadWrite);
        ASSERT_EQ(code.layout->images.size(), 1U);
        EXPECT_EQ(code.layout->images[0].name, "target_image");
        EXPECT_EQ(code.layout->images[0].stage, Package::Stage::Compute);
        EXPECT_EQ(code.layout->images[0].slot, 3);
        EXPECT_EQ(code.layout->images[0].type, Package::TextureType::Texture2D);
        EXPECT_EQ(code.layout->images[0].format, Package::ImageFormat::Rgba16f);
        EXPECT_EQ(code.layout->images[0].access, Package::Access::Write);
        EXPECT_EQ(code.compute.source, expected.compute.source);
        EXPECT_EQ(code.compute.entry, expected.compute.entry);
        EXPECT_EQ(code.compute.profile, expected.compute.profile);
        EXPECT_EQ(code.storageBuffers, expected.storageBuffers);
        EXPECT_EQ(code.images, expected.images);
    }
    EXPECT_EQ(fill.targets[0].compute.profile, "cs_5_0");
}

TEST_F(PackageWriterTest, ReadsBackTheTileInputsOfAProgram) {
    const Package written = compile(R"(@vs main_vs
void main() {
    gl_Position = vec4(0.0);
}
@end
@fs main_fs
@requires tileread
layout(input_attachment_index=1, binding=3) uniform usubpassInput marks;
layout(input_attachment_index=0, binding=2) uniform subpassInputMS light;
out vec4 frag_color;
void main() {
    frag_color = subpassLoad(light, gl_SampleID) * float(subpassLoad(marks).r);
}
@end
@program main main_vs main_fs
)",
                                    {.targets = {Package::Target::MslIos, Package::Target::Spirv}});
    const Package read = PackageReader::read(PackageWriter::write(written));

    const std::vector<Package::TileInput> expected = {{.name = "light", .slot = 2, .attachment = 0, .multisampled = true}, {.name = "marks", .slot = 3, .attachment = 1, .sampleType = Package::SampleType::Uint}};
    ASSERT_EQ(read.programs[0].targets.size(), 2U);
    const Package::Code& metal = read.programs[0].targets[0];
    const Package::Code& spirv = read.programs[0].targets[1];
    EXPECT_EQ(metal.layout->tileInputs, expected);
    EXPECT_EQ(spirv.layout->tileInputs, expected);
    EXPECT_EQ(metal.tileInputs, (std::map<int, Package::Binding>{{2, {.binding = 0}}, {3, {.binding = 1}}}));
    EXPECT_EQ(spirv.tileInputs, (std::map<int, Package::Binding>{{2, {.set = 1, .binding = 50}}, {3, {.set = 1, .binding = 51}}}));
}

// A program keeps the requirements of its stages and the code of the targets that have them, the target "port" follows the target that the tool of the port reads, and a block keeps the stages that read it.
TEST_F(PackageWriterTest, ReadsBackTheRequirementsOfProgramsAndTheStagesOfTheirBlocks) {
    const std::string source = std::string(kSource) + R"(@cs sum_cs
@requires subgroups
layout(binding=0) buffer values_buffer { float values[]; };
void main() {
    values[gl_GlobalInvocationID.x] = subgroupAdd(values[gl_GlobalInvocationID.x]);
}
@end
@program sum sum_cs
)";
    Package written = compile(source, {.targets = {Package::Target::Hlsl5, Package::Target::Wgsl}});
    for (Package::Program& program : written.programs) {
        if (program.kind == Package::Kind::Render) {
            Package::Code port = program.targets.front();
            port.target = Package::Target::Port;
            program.targets.push_back(std::move(port));
        }
    }
    const Package read = PackageReader::read(PackageWriter::write(written));

    ASSERT_EQ(read.programs.size(), 3U);
    EXPECT_EQ(read.programs[0].requirements, 0U);
    EXPECT_EQ(read.programs[0].targets.back().target, Package::Target::Port);
    const Package::Program& sum = read.programs[2];
    EXPECT_EQ(sum.requirements, Package::requirementBit(Package::Requirement::Subgroups));
    ASSERT_EQ(sum.targets.size(), 1U);
    EXPECT_EQ(sum.targets[0].target, Package::Target::Wgsl);
    for (const Package::Block& block : read.programs[0].targets.front().layout->blocks) {
        const Package::Block& expected = *std::ranges::find(written.programs[0].targets.front().layout->blocks, block.slot, &Package::Block::slot);
        EXPECT_EQ(block.stages, expected.stages) << block.name;
    }

    Package unported = written;
    unported.programs[2].targets.insert(unported.programs[2].targets.begin(), unported.programs[0].targets.front());
    EXPECT_THROW(static_cast<void>(PackageWriter::write(unported)), std::invalid_argument);
}

TEST_F(PackageWriterTest, ReadsBackTheStreamFramesOfEachTarget) {
    // clang-format off
    const Package written = compile(R"(@vs main_vs
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding = 1, chroma = 4, conversion = 2) uniform textureFrame video;
layout(binding = 0) uniform sampler video_sampler;
out vec4 frag_color;
void main() {
    frag_color = haylen_sampleFrame(video, video_sampler, gl_FragCoord.xy);
}
@end
@program main main_vs main_fs
)", {.targets = {Package::Target::Hlsl5, Package::Target::Spirv}});
    // clang-format on
    const Package read = PackageReader::read(PackageWriter::write(written));

    ASSERT_EQ(read.programs.size(), 1U);
    ASSERT_EQ(read.programs[0].targets.size(), 2U);
    for (std::size_t index = 0; index < 2; ++index) {
        EXPECT_EQ(read.programs[0].targets[index].layout->frames, written.programs[0].targets[index].layout->frames);
    }
    const Package::Frame& planes = read.programs[0].targets[0].layout->frames.at(0);
    ASSERT_TRUE(planes.planes.has_value());
    EXPECT_EQ(planes.planes->chroma, 4);
    EXPECT_EQ(planes.planes->conversion, 2);
    EXPECT_FALSE(read.programs[0].targets[1].layout->frames.at(0).planes.has_value());
}

TEST_F(PackageWriterTest, RefusesProgramsWhoseCodeLeavesTheTargetsOfThePackageOrTheirOrder) {
    const Package package = compile(kSource, {.targets = {Package::Target::Glsl430, Package::Target::Wgsl}});

    Package swapped = package;
    std::ranges::reverse(swapped.programs[0].targets);
    EXPECT_THROW(static_cast<void>(PackageWriter::write(swapped)), std::invalid_argument);
    Package missing = package;
    missing.programs[1].targets.pop_back();
    EXPECT_THROW(static_cast<void>(PackageWriter::write(missing)), std::invalid_argument);
}

TEST_F(PackageWriterTest, ListsEveryDistinctSourceOnceWithTheSourcesOfEachTargetTogether) {
    const Package package = compile(kSource);

    std::set<std::pair<Package::Target, std::string>> distinct;
    for (const Package::Source& source : package.sources) {
        distinct.emplace(source.target, source.code.read());
    }
    EXPECT_EQ(distinct.size(), package.sources.size());
    EXPECT_TRUE(std::ranges::is_sorted(package.sources, {}, &Package::Source::target));
    for (const Package::Program& program : package.programs) {
        for (const Package::Code& code : program.targets) {
            EXPECT_LE(static_cast<int>(package.sources[static_cast<std::size_t>(code.fragment.source)].target), static_cast<int>(code.target));
        }
    }

    // The variants share their vertex stage, which compiles to the same source for each target.
    EXPECT_EQ(package.programs[0].targets[0].vertex.source, package.programs[1].targets[0].vertex.source);
    EXPECT_NE(package.programs[0].targets[0].fragment.source, package.programs[1].targets[0].fragment.source);
}

TEST_F(PackageWriterTest, CompressesTheChunksOfALargeTargetWithADictionaryOfItsSources) {
    Package package = compile(kSource, {.targets = {Package::Target::Glsl430}});
    EXPECT_EQ(readTables(PackageWriter::write(package)).dictionaries, 0U);

    // Sources of a hundred times the smallest dictionary, which repeat the same lines with numbers of their own.
    const std::size_t codeSize = 40000;
    const std::size_t count = PackageWriter::kSmallestDictionary * PackageWriter::kDictionaryShare / codeSize + 1;
    for (std::size_t source = 0; source < count; ++source) {
        std::string code;
        for (std::size_t line = 0; code.size() < codeSize; ++line) {
            code += std::format("vec4 value_{} = vec4({}.0, {}.5, uv.x * {}.0, 1.0);\n", line, (source * 7 + line) % 13, line % 5, source);
        }
        package.sources.push_back({.target = Package::Target::Glsl430, .code = PackedCode(code)});
    }
    const std::vector<std::uint8_t> bytes = PackageWriter::write(package);

    const Tables tables = readTables(bytes);
    EXPECT_EQ(tables.dictionaries, 1U);
    EXPECT_GT(tables.chunks, 1U);
    const Package read = PackageReader::read(bytes);
    ASSERT_EQ(read.sources.size(), package.sources.size());
    for (std::size_t source = 0; source < package.sources.size(); ++source) {
        EXPECT_EQ(read.sources[source].code, package.sources[source].code) << source;
    }
}

TEST_F(PackageWriterTest, StoresTheReflectionThatVariantsShareOnce) {
    const Package package = compile(makeVariedSource(), {.targets = {Package::Target::Glsl430, Package::Target::Wgsl}});
    const std::vector<std::uint8_t> bytes = PackageWriter::write(package);
    const Package read = PackageReader::read(bytes);

    ASSERT_EQ(read.programs.size(), 32U);
    EXPECT_EQ(read.programs[31].name, "sprite_a_b_c_d_e");
    EXPECT_EQ(read.programs[31].key, 0b111110U);
    EXPECT_EQ(readTables(bytes).layouts, 1U);
    // The variant with the tint has a reflection of its own, which adds its block and shares the vertex block, the attributes and the textures of the other one.
    const Tables tinted = readTables(PackageWriter::write(compile(kSource)));
    EXPECT_EQ(tinted.layouts, 2U);
    EXPECT_EQ(tinted.blocks, 2U);
    EXPECT_EQ(tinted.blockLists, 2U);
    EXPECT_EQ(tinted.attributeLists, 1U);
    EXPECT_EQ(tinted.textureLists, 1U);
    // The codes of the variants and of the targets share that reflection in memory too, compiled or read back.
    for (const Package* held : {&package, &read}) {
        for (const Package::Program& program : held->programs) {
            for (const Package::Code& code : program.targets) {
                EXPECT_EQ(code.layout, held->programs.front().targets.front().layout);
            }
        }
    }
    // Each target has one vertex source and 32 fragment sources, which take three chunks of at most 16 sources.
    EXPECT_EQ(readTables(bytes).chunks, 6U);
    // The chunks of DXIL hold twice the sources, so its 33 sources take two.
    EXPECT_EQ(readTables(PackageWriter::write(compile(makeVariedSource(), {.targets = {Package::Target::Dxil}}))).chunks, 2U);
    ASSERT_EQ(read.sources.size(), 66U);
    for (std::size_t index = 0; index < read.sources.size(); ++index) {
        EXPECT_EQ(read.sources[index].code, package.sources[index].code);
    }
    for (std::size_t program = 0; program < read.programs.size(); ++program) {
        EXPECT_EQ(read.programs[program].targets.front().layout->blocks.size(), package.programs[program].targets.front().layout->blocks.size());
        EXPECT_EQ(read.programs[program].targets[1].fragment.source, package.programs[program].targets[1].fragment.source);
    }
}

TEST_F(PackageWriterTest, OrdersTheSourcesOfATargetByTheirStageTheirSizeAndTheSmallestKeyOfTheirVariants) {
    const Package package = compile(makeVariedSource(), {.targets = {Package::Target::Glsl430, Package::Target::Wgsl}});

    std::vector<std::tuple<int, std::size_t, std::uint64_t>> places(package.sources.size(), {0, 0, ~std::uint64_t{0}});
    for (const Package::Program& program : package.programs) {
        for (const Package::Code& code : program.targets) {
            for (const auto& [stage, source] : {std::pair(0, code.vertex.source), std::pair(1, code.fragment.source)}) {
                const auto used = static_cast<std::size_t>(source);
                const std::uint64_t key = std::min(std::get<2>(places[used]), program.key);
                places[used] = {stage, package.sources[used].code.size(), key};
            }
        }
    }
    for (std::size_t source = 1; source < package.sources.size(); ++source) {
        if (package.sources[source].target == package.sources[source - 1].target) {
            EXPECT_LE(places[source - 1], places[source]) << source;
        }
    }
}

TEST_F(PackageWriterTest, WritesTheSameBytesForTheSameSource) {
    const std::vector<std::uint8_t> first = PackageWriter::write(compile(kSource, {.threads = 1}));
    EXPECT_EQ(PackageWriter::write(compile(kSource, {.threads = 8})), first);
    EXPECT_EQ(PackageWriter::write(compile(kSource)), first);

    // The order of the sources follows their stages, their sizes and the keys of their variants, whatever the order the threads finish in.
    const std::string varied = makeVariedSource();
    const std::vector<std::uint8_t> ordered = PackageWriter::write(compile(varied, {.targets = {Package::Target::Glsl430}, .threads = 1}));
    EXPECT_EQ(PackageWriter::write(compile(varied, {.targets = {Package::Target::Glsl430}, .threads = 8})), ordered);
}

TEST_F(PackageWriterTest, RefusesBytesThatAreNoPackage) {
    std::vector<std::uint8_t> bytes = PackageWriter::write(compile(kSource));

    std::vector<std::uint8_t> version = bytes;
    version[8] = 5;
    EXPECT_THROW(static_cast<void>(PackageReader::read(version)), std::runtime_error);
    EXPECT_THROW(static_cast<void>(PackageReader::read(std::span(bytes).first(bytes.size() - 1))), std::runtime_error);
    bytes[24] ^= 0xFFU;
    EXPECT_THROW(static_cast<void>(PackageReader::read(bytes)), std::runtime_error);
}

// A name leaves out the features that its variant takes without showing them, the programs keep the order of the source, and the two orders at the end of the index find a program by its name and by its features.
TEST_F(PackageWriterTest, NamesProgramsByTheFeaturesTheyShowAndOrdersThemByNameAndByFeatures) {
    const std::string source = std::string(kSource) + "@feature plain PLAIN\n@program banner main_vs main_fs\n@variants banner plain [tinted]\n";
    const Package written = compile(source, {.targets = {Package::Target::Glsl430}});
    const std::vector<std::uint8_t> bytes = PackageWriter::write(written);
    const Package read = PackageReader::read(bytes);

    std::vector<std::tuple<std::string, std::uint64_t, std::uint64_t>> programs;
    for (const Package::Program& program : read.programs) {
        programs.emplace_back(program.name, program.key, program.shown);
    }
    EXPECT_EQ(programs, (std::vector<std::tuple<std::string, std::uint64_t, std::uint64_t>>{{"sprite", 0, 0}, {"sprite_tinted", 1, 1}, {"banner", 2, 0}, {"banner_tinted", 3, 1}}));

    const std::vector<std::uint8_t> index = readIndex(bytes);
    ByteReader orders(std::span(index).last(32));
    std::vector<std::uint32_t> numbers(8);
    std::ranges::generate(numbers, [&orders] { return orders.readWord(); });
    EXPECT_EQ(numbers, (std::vector<std::uint32_t>{2, 3, 0, 1, 0, 1, 2, 3}));

    // A program out of its order, one past the programs and one that the order names twice are refused.
    for (const std::uint8_t number : {std::uint8_t{0}, std::uint8_t{4}, std::uint8_t{2}}) {
        std::vector<std::uint8_t> changed = index;
        changed[changed.size() - 4] = number;
        EXPECT_THROW(static_cast<void>(PackageReader::read(withIndex(bytes, changed))), std::runtime_error) << static_cast<int>(number);
    }

    Package repeated = written;
    repeated.programs[1] = repeated.programs[0];
    EXPECT_THROW(static_cast<void>(PackageWriter::write(repeated)), std::invalid_argument);
    Package misnamed = written;
    misnamed.programs[1].name = "sprite_plain";
    EXPECT_THROW(static_cast<void>(PackageWriter::write(misnamed)), std::invalid_argument);
}

TEST_F(PackageWriterTest, SavesThroughATemporaryFileThatReplacesThePackage) {
    const std::filesystem::path path = write("out/sprite.shader", "old contents");
    const std::vector<std::uint8_t> package = PackageWriter::write(compile(kSource));

    PackageWriter::save(package, path);

    EXPECT_EQ(readFile(path), package);
    std::vector<std::filesystem::path> files;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(path.parent_path())) {
        files.push_back(entry.path().filename());
    }
    EXPECT_EQ(files, std::vector<std::filesystem::path>{"sprite.shader"});
}

TEST_F(PackageWriterTest, ReportsPackagesThatCannotBeWritten) {
    const std::vector<std::uint8_t> package = PackageWriter::write(compile(kSource));

    EXPECT_THROW(PackageWriter::save(package, folder.getPath() / "missing" / "sprite.shader"), std::runtime_error);
}

} // namespace haylen::shaderc::test
