#include <algorithm>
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
#include <vector>

#include <gtest/gtest.h>
#include <zstd.h>

#include "ByteReader.hpp"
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

    // The counts of the chunks and of the reflections that the index of a package holds.
    struct Tables {
        std::size_t chunks = 0;
        std::size_t layouts = 0;
    };

    static Tables readTables(std::span<const std::uint8_t> bytes) {
        ByteReader header(bytes.subspan(12, 8));
        const std::uint32_t packed = header.readWord();
        std::vector<std::uint8_t> decoded(header.readWord());
        EXPECT_EQ(ZSTD_decompress(decoded.data(), decoded.size(), bytes.subspan(20, packed).data(), packed), decoded.size());
        ByteReader index(decoded);
        static_cast<void>(index.readString());
        const std::uint8_t features = index.readByte();
        for (std::uint8_t feature = 0; feature < features; ++feature) {
            static_cast<void>(index.readString());
            const std::uint8_t defines = index.readByte();
            for (std::uint8_t define = 0; define < defines; ++define) {
                static_cast<void>(index.readString());
            }
        }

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

        static_cast<void>(index.readBytes(index.readByte()));
        Tables tables{.chunks = index.readWord()};
        static_cast<void>(index.readBytes(tables.chunks * 12));
        const std::uint32_t sources = index.readWord();
        static_cast<void>(index.readBytes(sources * std::size_t{17}));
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
    EXPECT_EQ(read.properties, written.properties);
    ASSERT_EQ(read.properties.size(), 1U);
    EXPECT_EQ(read.properties[0], (Package::Property{.name = "tint", .color = true, .range = Package::Property::Range{.minimum = 0.0F, .maximum = 2.0F}, .unit = "nits", .group = "Sprite tint"}));
    ASSERT_EQ(read.programs.size(), 2U);
    EXPECT_EQ(read.programs[0].name, "sprite");
    EXPECT_EQ(read.programs[0].key, 0U);
    EXPECT_EQ(read.programs[1].name, "sprite_tinted");
    EXPECT_EQ(read.programs[1].program, "sprite");
    EXPECT_EQ(read.programs[1].key, 1U);

    const Package::Layout& tinted = read.programs[1].targets.front().layout;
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

TEST_F(PackageWriterTest, ListsEveryDistinctSourceOnceWithTheSourcesOfEachTargetTogether) {
    const Package package = compile(kSource);

    std::set<std::pair<Package::Target, std::string>> distinct;
    for (const Package::Source& source : package.sources) {
        distinct.emplace(source.target, source.code);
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

TEST_F(PackageWriterTest, StoresTheReflectionThatVariantsShareOnce) {
    const Package package = compile(makeVariedSource(), {.targets = {Package::Target::Glsl430, Package::Target::Wgsl}});
    const std::vector<std::uint8_t> bytes = PackageWriter::write(package);
    const Package read = PackageReader::read(bytes);

    ASSERT_EQ(read.programs.size(), 32U);
    EXPECT_EQ(read.programs[31].name, "sprite_a_b_c_d_e");
    EXPECT_EQ(read.programs[31].key, 0b111110U);
    EXPECT_EQ(readTables(bytes).layouts, 1U);
    EXPECT_EQ(readTables(PackageWriter::write(compile(kSource))).layouts, 2U);
    // Each target has one vertex source and 32 fragment sources, which take three chunks of at most 16 sources.
    EXPECT_EQ(readTables(bytes).chunks, 6U);
    ASSERT_EQ(read.sources.size(), 66U);
    for (std::size_t index = 0; index < read.sources.size(); ++index) {
        EXPECT_EQ(read.sources[index].code, package.sources[index].code);
    }
    for (std::size_t program = 0; program < read.programs.size(); ++program) {
        EXPECT_EQ(read.programs[program].targets.front().layout.blocks.size(), package.programs[program].targets.front().layout.blocks.size());
        EXPECT_EQ(read.programs[program].targets[1].fragment.source, package.programs[program].targets[1].fragment.source);
    }
}

TEST_F(PackageWriterTest, OrdersTheSourcesOfATargetByTheSmallestKeyOfTheirVariants) {
    const Package package = compile(makeVariedSource(), {.targets = {Package::Target::Glsl430, Package::Target::Wgsl}});

    std::vector<std::uint64_t> keys(package.sources.size(), ~std::uint64_t{0});
    for (const Package::Program& program : package.programs) {
        for (const Package::Code& code : program.targets) {
            for (const int source : {code.vertex.source, code.fragment.source}) {
                keys[static_cast<std::size_t>(source)] = std::min(keys[static_cast<std::size_t>(source)], program.key);
            }
        }
    }
    for (std::size_t source = 1; source < package.sources.size(); ++source) {
        if (package.sources[source].target == package.sources[source - 1].target) {
            EXPECT_LE(keys[source - 1], keys[source]) << source;
        }
    }
}

TEST_F(PackageWriterTest, WritesTheSameBytesForTheSameSource) {
    const std::vector<std::uint8_t> first = PackageWriter::write(compile(kSource, {.threads = 1}));
    EXPECT_EQ(PackageWriter::write(compile(kSource, {.threads = 8})), first);
    EXPECT_EQ(PackageWriter::write(compile(kSource)), first);

    // The order of the sources follows the keys of the variants, whatever the order the threads finish in.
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

TEST_F(PackageWriterTest, SavesThroughATemporaryFileThatReplacesThePackage) {
    const std::filesystem::path path = write("out/sprite.shader", "old contents");
    const Package package = compile(kSource);

    PackageWriter::save(package, path);

    EXPECT_EQ(readFile(path), PackageWriter::write(package));
    std::vector<std::filesystem::path> files;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(path.parent_path())) {
        files.push_back(entry.path().filename());
    }
    EXPECT_EQ(files, std::vector<std::filesystem::path>{"sprite.shader"});
}

TEST_F(PackageWriterTest, ReportsPackagesThatCannotBeWritten) {
    const Package package = compile(kSource);

    EXPECT_THROW(PackageWriter::save(package, folder.getPath() / "missing" / "sprite.shader"), std::runtime_error);
}

} // namespace haylen::shaderc::test
