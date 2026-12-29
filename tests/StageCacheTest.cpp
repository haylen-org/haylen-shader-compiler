#include "StageCache.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "ToolProcess.hpp"
#include "haylen/shaderc/PackageWriter.hpp"
#include "support/CompilerFixture.hpp"
#include "support/TargetValidator.hpp"

namespace haylen::shaderc::test {

class StageCacheTest : public CompilerFixture {
  protected:
    static constexpr std::string_view kSource = R"(@vs main_vs
layout(location = 0) in vec4 position;

void main() {
    gl_Position = position;
}
@end

@fs main_fs
layout(binding = 0) uniform main_fs_params {
    vec4 tint;
    vec4 shade;
};
out vec4 color;

void main() {
    color = tint * 0.5;
}
@end

@program main main_vs main_fs
)";

    // Each distinct stage takes one entry for its declarations and one for its code, and one more for each translation, container or library.
    static constexpr std::size_t kStages = 2;

    const std::filesystem::path cache = folder.getPath() / "cache";

    std::vector<std::uint8_t> compileWith(std::string_view text, Compiler::Options options) const {
        options.cache = cache;
        return PackageWriter::write(compile(text, options));
    }

    // The entries of the cache with their bytes.
    std::map<std::filesystem::path, std::string> list() const {
        std::map<std::filesystem::path, std::string> entries;
        for (const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator(cache)) {
            if (entry.is_regular_file()) {
                entries.emplace(entry.path(), ToolProcess::readFile(entry.path()));
            }
        }
        return entries;
    }

    // Dates the last use of every entry back by the time given and returns the bytes that the entries take.
    std::uintmax_t age(std::chrono::hours time) const {
        std::uintmax_t size = 0;
        for (const auto& [path, bytes] : list()) {
            std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now() - time);
            size += bytes.size();
        }
        return size;
    }

    static StageCache::Bytes bytesOf(std::string_view text) {
        return {text.begin(), text.end()};
    }

    static StageCache::Bytes refuse() {
        throw std::logic_error("The step ran again.");
    }
};

TEST_F(StageCacheTest, GivesTheSamePackageFromTheStagesThatItKeeps) {
    const std::vector<std::uint8_t> without = PackageWriter::write(compile(kSource));
    const std::vector<std::uint8_t> first = compileWith(kSource, {});
    const auto entries = list();
    const std::vector<std::uint8_t> second = compileWith(kSource, {});

    EXPECT_EQ(first, without);
    EXPECT_EQ(second, without);
    EXPECT_FALSE(entries.empty());
    EXPECT_EQ(list(), entries);
}

TEST_F(StageCacheTest, CompilesOnlyTheStagesThatAChangeReaches) {
    const Compiler::Options options{.targets = {Package::Target::Dxil}};
    static_cast<void>(compileWith(kSource, options));
    ASSERT_EQ(list().size(), 4 * kStages);

    std::string changed(kSource);
    changed.replace(changed.find("0.5"), 3, "0.7");
    const std::vector<std::uint8_t> package = compileWith(changed, options);
    EXPECT_EQ(list().size(), 4 * (kStages + 1));
    EXPECT_EQ(package, PackageWriter::write(compile(changed, options)));
}

// One folder serves compilations that differ in one thing each, and every package has to be the one that a compilation without a cache writes.
TEST_F(StageCacheTest, TellsEveryChangeOfTheSourceItsIncludesAndTheOptionsApart) {
    static constexpr std::string_view kIncluding = R"(@feature bright BRIGHT
@include tint.glsl
@vs main_vs
layout(location = 0) in vec4 position;

void main() {
    gl_Position = position;
}
@end

@fs main_fs
@include_block tint
layout(binding = 0) uniform texture2D image;
layout(binding = 0) uniform sampler image_sampler;
out vec4 color;

void main() {
    color = tint(texture(sampler2D(image, image_sampler), gl_FragCoord.xy));
#ifdef BRIGHT
    color *= 2.0;
#endif
}
@end

@program main main_vs main_fs
@variants main [bright]
)";
    std::string moved(kIncluding);
    moved.replace(moved.find("binding = 0) uniform texture2D"), 11, "binding = 3");
    std::string brighter(kIncluding);
    brighter.replace(brighter.find("2.0"), 3, "4.0");
    const std::string plain = "@block tint\nvec4 tint(vec4 color) { return color * 0.5; }\n@end\n";
    const std::string turned = "@block tint\nvec4 tint(vec4 color) { return color.bgra * 0.5; }\n@end\n";

    struct Case {
        std::string_view name;
        std::string text;
        std::string included;
        Compiler::Options options;
    };
    std::vector<Case> cases = {
        {"source", std::string(kIncluding), plain, {}}, {"include", std::string(kIncluding), turned, {}}, {"binding", moved, plain, {}}, {"feature", brighter, plain, {}}, {"left out feature", std::string(kIncluding), plain, {.without = {"bright"}}}, {"source map", std::string(kIncluding), plain, {.sourceMap = true}},
    };
    for (const Package::Target target : Package::kTargets) {
        cases.push_back({Package::targetName(target), std::string(kIncluding), plain, {.targets = {target}}});
    }

    std::set<std::vector<std::uint8_t>> packages;
    for (int pass = 0; pass < 2; ++pass) {
        for (const Case& change : cases) {
            write("tint.glsl", change.included);
            const std::vector<std::uint8_t> package = PackageWriter::write(compile(change.text, change.options));
            EXPECT_EQ(compileWith(change.text, change.options), package) << change.name;
            packages.insert(package);
        }
    }
    EXPECT_EQ(packages.size(), cases.size());
}

// A comment and an empty line move the code of every stage and change none.
TEST_F(StageCacheTest, FindsAStageByItsCodeAndNotByItsLines) {
    std::string moved = "// A comment.\n" + std::string(kSource);
    moved.insert(moved.find("    color = "), "\n    // Another comment.\n");
    for (const bool sourceMap : {false, true}) {
        const Compiler::Options options{.targets = {Package::Target::MslMacos, Package::Target::Spirv}, .sourceMap = sourceMap};
        static_cast<void>(compileWith(kSource, options));
        const auto entries = list();
        static_cast<void>(compileWith(moved, options));
        EXPECT_EQ(list(), entries);
    }
}

// One folder serves the source before and after each kind of change, and every line of the code has to name the place that it has in the source of its own compilation.
TEST_F(StageCacheTest, PlacesEveryLineWhereTheSourceHoldsIt) {
    static constexpr std::string_view kLit = R"(@feature lit LIT
@include light.glsl
@vs main_vs
in vec2 corner;
out vec2 place;
void main() {
    place = corner;
    gl_Position = vec4(corner, 0.0, 1.0);
}
@end
@fs main_fs
layout(binding = 0) uniform main_fs_params {
    vec4 tint;
};
in vec2 place;
out vec4 color;
@include_block light
void main() {
    vec4 shade = lightOf(place) * tint;
    shade.a = 1.0;
#ifdef LIT
    shade.rgb *= 3.0;
#endif
    color = shade;
}
@end
@program main main_vs main_fs
@variants main [lit]
)";
    static constexpr std::string_view kLight = "@block light\nvec4 lightOf(vec2 at) {\n    float power = dot(at, at);\n    return vec4(power);\n}\n@end\n";
    // clang-format off
    const auto change = [](std::string_view text, std::string_view from, std::string_view to) {
        std::string changed(text);
        return changed.replace(changed.find(from), from.size(), to);
    };
    // clang-format on

    struct Case {
        std::string_view name;
        std::string text;
        std::string included;
    };
    const std::vector<Case> cases = {
        {"source", std::string(kLit), std::string(kLight)}, {"comment", change(kLit, "    shade.a = 1.0;\n", "    // The shade is opaque.\n    shade.a = 1.0;\n"), std::string(kLight)}, {"added line", change(kLit, "    shade.a = 1.0;\n", "    shade.a = 1.0;\n    shade.r += 0.5;\n"), std::string(kLight)}, {"line of an include", std::string(kLit), change(kLight, "    return", "    power += 0.25;\n    return")}, {"line of a feature", change(kLit, "3.0", "4.0"), std::string(kLight)}, {"line in the source", change(kLit, "@include_block light\n", "@include_block light\nfloat half_of(float value) { return value * 0.5; }\n"), std::string(kLight)}, {"line in the include", std::string(kLit), change(kLight, "@end\n", "float half_of(float value) { return value * 0.5; }\n@end\n")}, {"statements on one line", change(kLit, "tint;\n    shade.a", "tint; shade.a"), std::string(kLight)},
    };
    for (const bool sourceMap : {false, true}) {
        const Compiler::Options options{.targets = {Package::Target::MslMacos, Package::Target::Hlsl5, Package::Target::Dxil, Package::Target::Spirv, Package::Target::Wgsl}, .sourceMap = sourceMap};
        for (const Case& compiled : cases) {
            write("light.glsl", compiled.included);
            const std::vector<std::uint8_t> package = PackageWriter::write(compile(compiled.text, options));
            EXPECT_EQ(compileWith(compiled.text, options), package) << compiled.name;
        }
    }
}

// The second pass over the changes finds every package of the first one whole.
TEST_F(StageCacheTest, TakesAWholePackageOnlyForTheSameFilesAndOptions) {
    static constexpr std::string_view kIncluding = R"(@feature bright BRIGHT
@include tint.glsl
@cs main_cs
@include_block tint
layout(local_size_x = 1) in;
layout(std430, binding = 0) buffer main_cs_values {
    vec4 value;
};
void main() {
#ifdef BRIGHT
    value += tint;
#endif
    value *= tint;
}
@end
@program main main_cs
@variants main [bright]
)";
    struct Case {
        std::string_view included;
        Compiler::Options options;
    };
    const std::vector<Case> cases = {
        {"@block tint\nconst vec4 tint = vec4(0.5);\n@end\n", {}}, {"@block tint\nconst vec4 tint = vec4(0.7);\n@end\n", {}}, {"@block tint\nconst vec4 tint = vec4(0.5);\n@end\n", {.without = {"bright"}}}, {"@block tint\nconst vec4 tint = vec4(0.5);\n@end\n", {.sourceMap = true}}, {"@block tint\nconst vec4 tint = vec4(0.5);\n@end\n", {.fastCompression = true}}, {"@block tint\nconst vec4 tint = vec4(0.5);\n@end\n", {.targets = {Package::Target::Wgsl}}},
    };
    std::vector<std::vector<std::uint8_t>> packages;
    for (const Case& change : cases) {
        write("tint.glsl", change.included);
        packages.push_back(PackageWriter::write(compile(kIncluding, change.options), change.options.fastCompression ? PackageWriter::kFastLevel : PackageWriter::kStrongLevel));
        Compiler::Options options = change.options;
        options.input = folder.getPath() / "shader.glsl";
        options.cache = cache;
        EXPECT_EQ(compiler.compilePackage(options), packages.back());
    }

    const auto entries = list();
    for (std::size_t change = 0; change < cases.size(); ++change) {
        write("tint.glsl", cases[change].included);
        Compiler::Options options = cases[change].options;
        options.input = folder.getPath() / "shader.glsl";
        options.cache = cache;
        EXPECT_EQ(compiler.compilePackage(options), packages[change]);
    }
    EXPECT_EQ(list(), entries);
}

// Every change compiles after the source it changes, and its package has to be the one that a compilation without a cache writes. A change that only moves the code finds the package of the source, and one that a line or a backslash gives a meaning compiles its own.
TEST_F(StageCacheTest, TakesAWholePackageForCodeThatOnlyMoves) {
    struct Case {
        std::string_view name;
        std::string body;
        std::string changed;
        bool sourceMap = false;
        bool moves = true;
    };
    const std::vector<Case> cases = {
        {"comments and empty lines", "    value = 1.0;\n", "\n    // A comment.\n    /* A block\n\n    of two lines. */\n    value = 1.0; // One.\n"}, {"commented code", "    value = 2.0;\n    value += 1.0;\n", "    value = 2.0;\n    // value += 1.0;\n", false, false}, {"a line in a block comment", "    value = 3.0; /*\n*/  value += 1.0;\n", "    value = 3.0; /*\n    value += 1.0;*/\n", false, false}, {"a numbered line", "    value = float(__LINE__);\n", "\n    value = float(__LINE__);\n", false, false}, {"an empty line after a backslash", "#define ADD value += 1.0; \\\n    value += 2.0;\n    ADD\n", "#define ADD value += 1.0; \\\n\n    value += 2.0;\n    ADD\n", false, false}, {"a source map", "    value = 5.0;\n", "\n    value = 5.0;\n", true, false},
    };
    for (const Case& change : cases) {
        SCOPED_TRACE(change.name);
        const Compiler::Options options{.targets = {Package::Target::Wgsl, Package::Target::MslMacos}, .sourceMap = change.sourceMap};
        std::size_t before = 0;
        for (const std::string& body : {change.body, change.changed}) {
            const std::string text = "@cs main_cs\nlayout(local_size_x = 1) in;\nlayout(std430, binding = 0) buffer main_cs_values {\n    float value;\n};\nvoid main() {\n" + body + "}\n@end\n@program main main_cs\n";
            const std::vector<std::uint8_t> expected = PackageWriter::write(compile(text, options));
            before = std::filesystem::exists(cache) ? list().size() : 0;
            Compiler::Options cached = options;
            cached.input = folder.getPath() / "shader.glsl";
            cached.cache = cache;
            EXPECT_EQ(compiler.compilePackage(cached), expected);
        }
        EXPECT_EQ(list().size() == before, change.moves);
    }
}

TEST_F(StageCacheTest, MakesTheEntriesOfDamagedFilesAgain) {
    const std::vector<std::uint8_t> first = compileWith(kSource, {});
    const auto entries = list();
    std::size_t place = 0;
    for (const auto& [path, bytes] : entries) {
        // One file is empty, one ends early and one holds another byte.
        std::string damaged = place % 3 == 0 ? std::string() : place % 3 == 1 ? bytes.substr(0, bytes.size() / 2) : bytes;
        if (place % 3 == 2) {
            damaged[damaged.size() / 2] = static_cast<char>(~damaged[damaged.size() / 2]);
        }
        ToolProcess::writeFile(path, damaged);
        ++place;
    }

    EXPECT_EQ(compileWith(kSource, {}), first);
    EXPECT_EQ(list(), entries);
}

TEST_F(StageCacheTest, KeepsTheMetalLibrariesOfEveryTarget) {
    if (!TargetValidator::canValidateMetal()) {
        GTEST_SKIP() << "The Metal toolchain of Xcode is not installed, so no Metal library compiles.";
    }
    const Compiler::Options options{.targets = {Package::Target::MslMacos, Package::Target::MslIos}, .metalLibraries = {{.target = Package::Target::MslMacos, .sdk = "macosx", .triple = "air64-apple-macos12.0"}, {.target = Package::Target::MslIos, .sdk = "iphoneos", .triple = "air64-apple-ios15.0"}}, .sourceMap = true};
    const std::vector<std::uint8_t> first = compileWith(kSource, options);
    const auto entries = list();

    // A library with its source records the folder that it compiled in, so only a library of the cache has the same bytes.
    EXPECT_EQ(compileWith(kSource, options), first);
    EXPECT_EQ(list(), entries);
    EXPECT_EQ(entries.size(), 6 * kStages);
}

TEST_F(StageCacheTest, TellsTheStepsAndTheInputsApart) {
    const StageCache kept(cache);
    EXPECT_EQ(kept.take(StageCache::Step::Dxil, bytesOf("a"), [] { return bytesOf("one"); }), bytesOf("one"));
    EXPECT_EQ(kept.take(StageCache::Step::MetalLibrary, bytesOf("a"), [] { return bytesOf("two"); }), bytesOf("two"));
    EXPECT_EQ(kept.take(StageCache::Step::Dxil, bytesOf("ab"), [] { return bytesOf(""); }), bytesOf(""));

    EXPECT_EQ(kept.take(StageCache::Step::Dxil, bytesOf("a"), refuse), bytesOf("one"));
    EXPECT_EQ(kept.take(StageCache::Step::MetalLibrary, bytesOf("a"), refuse), bytesOf("two"));
    EXPECT_EQ(kept.take(StageCache::Step::Dxil, bytesOf("ab"), refuse), bytesOf(""));
}

TEST_F(StageCacheTest, NeverReadsTheEntriesOfAnotherCompiler) {
    const StageCache kept(cache);
    const StageCache other(cache, "another digest");
    EXPECT_EQ(kept.take(StageCache::Step::Dxil, bytesOf("a"), [] { return bytesOf("one"); }), bytesOf("one"));
    EXPECT_EQ(other.take(StageCache::Step::Dxil, bytesOf("a"), [] { return bytesOf("two"); }), bytesOf("two"));

    EXPECT_EQ(kept.take(StageCache::Step::Dxil, bytesOf("a"), refuse), bytesOf("one"));
    EXPECT_EQ(other.take(StageCache::Step::Dxil, bytesOf("a"), refuse), bytesOf("two"));
}

TEST_F(StageCacheTest, LetsGoOfTheEntriesThatWereNotUsedForTheLongestTime) {
    const StageCache kept(cache);
    constexpr std::size_t kEntries = 10;
    for (std::size_t entry = 0; entry < kEntries; ++entry) {
        static_cast<void>(kept.take(StageCache::Step::Dxil, bytesOf(std::to_string(entry)), [] { return bytesOf("result"); }));
    }
    const std::uintmax_t size = age(std::chrono::hours(25));
    EXPECT_EQ(kept.take(StageCache::Step::Dxil, bytesOf("0"), refuse), bytesOf("result"));

    EXPECT_EQ(kept.shrink(size), size);
    EXPECT_EQ(list().size(), kEntries);
    EXPECT_LE(kept.shrink(size / 2), size / 2);
    EXPECT_LT(list().size(), kEntries / 2);
    EXPECT_EQ(kept.take(StageCache::Step::Dxil, bytesOf("0"), refuse), bytesOf("result"));
}

TEST_F(StageCacheTest, KeepsTheEntriesOfAPackageAsLongAsThePackage) {
    const StageCache made(cache);
    static_cast<void>(made.take(StageCache::Step::Stage, bytesOf("kept"), [] { return bytesOf("stage"); }));
    made.keepPackage(bytesOf("source"), bytesOf("package"));
    const StageCache other(cache);
    static_cast<void>(other.take(StageCache::Step::Stage, bytesOf("left"), [] { return bytesOf("stage"); }));
    const std::uintmax_t size = age(std::chrono::hours(25));

    const StageCache kept(cache);
    EXPECT_EQ(kept.findPackage(bytesOf("source")), bytesOf("package"));
    EXPECT_LT(kept.shrink(size - 1), size);
    EXPECT_EQ(kept.take(StageCache::Step::Stage, bytesOf("kept"), refuse), bytesOf("stage"));
    EXPECT_FALSE(kept.find(StageCache::Step::Stage, bytesOf("left")));
}

TEST_F(StageCacheTest, KeepsWhatTheLastDayUsedWhateverTheSizeIs) {
    const StageCache kept(cache);
    static_cast<void>(kept.take(StageCache::Step::Dxil, bytesOf("old"), [] { return bytesOf("result"); }));
    static_cast<void>(age(std::chrono::hours(25)));
    const StageCache other(cache);
    static_cast<void>(other.take(StageCache::Step::Dxil, bytesOf("new"), [] { return bytesOf("result"); }));

    EXPECT_GT(kept.shrink(1), 1U);
    EXPECT_FALSE(kept.find(StageCache::Step::Dxil, bytesOf("old")));
    EXPECT_EQ(kept.take(StageCache::Step::Dxil, bytesOf("new"), refuse), bytesOf("result"));
}

TEST_F(StageCacheTest, TrimsToTheSizeOfTheOptionsAndTellsWhatTheLastDayTakesPastIt) {
    std::uintmax_t taken = 0;
    const auto overflowed = [&taken](std::uintmax_t bytes) { taken = bytes; };
    static_cast<void>(compileWith(kSource, {.targets = {Package::Target::Wgsl}, .cacheOverflowed = overflowed}));
    EXPECT_FALSE(list().empty());
    EXPECT_EQ(taken, 0U);

    static_cast<void>(compileWith(kSource, {.targets = {Package::Target::Wgsl}, .cacheSize = 1, .cacheOverflowed = overflowed}));
    EXPECT_EQ(taken, age(std::chrono::hours(25)));

    static_cast<void>(StageCache(cache).shrink(1));
    EXPECT_TRUE(list().empty());
}

TEST_F(StageCacheTest, ReportsAFolderThatCannotBeCreated) {
    const std::filesystem::path file = write("taken", "A file.");
    EXPECT_THROW(StageCache(file / "cache"), std::runtime_error);
}

} // namespace haylen::shaderc::test
