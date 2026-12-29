#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "ToolProcess.hpp"
#include "support/CompilerFixture.hpp"

namespace haylen::shaderc::test {

// Puts scripts that act as the toolchain of Xcode first on the path, whose compiler writes its version, its arguments and the code into the library, so a test changes the versions of the compiler and of the SDK without another Xcode.
class MetalToolchainTest : public CompilerFixture {
  protected:
    static constexpr std::string_view kSource = R"(@vs main_vs
layout(location = 0) in vec4 position;

void main() {
    gl_Position = position;
}
@end

@fs main_fs
out vec4 color;

void main() {
    color = vec4(1.0);
}
@end

@program main main_vs main_fs
)";

    static constexpr std::string_view kXcrun = R"(#!/bin/sh
case "$3 $4" in
    "-f metal") echo "$TOOLCHAIN/metal" ;;
    "--show-sdk-path ") echo "/sdk/$2" ;;
    "--show-sdk-build-version ") cat "$TOOLCHAIN/sdk" ;;
    *) exit 1 ;;
esac
)";

    static constexpr std::string_view kMetal = R"(#!/bin/sh
if [ "$1" = "--version" ]; then
    exec cat "$TOOLCHAIN/version"
fi
echo run >> "$TOOLCHAIN/runs"
sdk="$2"
triple="$4"
code="$6"
library="$8"
{ cat "$TOOLCHAIN/version" "$TOOLCHAIN/sdk"; echo "$sdk $triple"; cat "$code"; } > "$library"
)";

    const std::filesystem::path tools = folder.getPath() / "tools";
    std::string path;

    void SetUp() override {
        const char* const inherited = std::getenv("PATH");
        ASSERT_NE(inherited, nullptr);
        path = inherited;
        ASSERT_EQ(setenv("PATH", (tools.string() + ":" + path).c_str(), 1), 0);
        ASSERT_EQ(setenv("TOOLCHAIN", tools.c_str(), 1), 0);
        for (const auto& [name, script] : {std::pair{"xcrun", kXcrun}, std::pair{"metal", kMetal}}) {
            const std::filesystem::path tool = write(std::filesystem::path("tools") / name, script);
            std::filesystem::permissions(tool, std::filesystem::perms::owner_all);
        }
        setVersions("compiler 1", "sdk 1");
    }

    void TearDown() override {
        setenv("PATH", path.c_str(), 1);
        unsetenv("TOOLCHAIN");
    }

    void setVersions(std::string_view compiler, std::string_view sdk) const {
        write("tools/version", compiler);
        write("tools/sdk", sdk);
    }

    std::vector<std::vector<std::uint8_t>> build(const std::string& sdk, const std::string& triple, std::optional<std::filesystem::path> cache) const {
        const Package package = compile(kSource, {.targets = {Package::Target::MslMacos}, .metalLibraries = {{.target = Package::Target::MslMacos, .sdk = sdk, .triple = triple}}, .cache = std::move(cache)});
        std::vector<std::vector<std::uint8_t>> libraries;
        for (const Package::Source& source : package.sources) {
            libraries.push_back(source.library);
        }
        return libraries;
    }

    std::size_t countRuns() const {
        return ToolProcess::readFile(tools / "runs").size() / std::string_view("run\n").size();
    }
};

TEST_F(MetalToolchainTest, CompilesAgainForAnotherCompilerSdkOrTriple) {
    struct Case {
        std::string_view compiler;
        std::string_view version;
        std::string sdk;
        std::string triple;
    };
    const std::vector<Case> cases = {
        {"compiler 1", "sdk 1", "macosx", "air64-apple-macos12.0"}, {"compiler 2", "sdk 1", "macosx", "air64-apple-macos12.0"}, {"compiler 1", "sdk 2", "macosx", "air64-apple-macos12.0"}, {"compiler 1", "sdk 1", "iphoneos", "air64-apple-macos12.0"}, {"compiler 1", "sdk 1", "macosx", "air64-apple-macos14.0"},
    };
    const std::filesystem::path cache = folder.getPath() / "cache";
    constexpr std::size_t kStages = 2;
    for (int pass = 0; pass < 2; ++pass) {
        for (const Case& change : cases) {
            setVersions(change.compiler, change.version);
            const auto without = build(change.sdk, change.triple, std::nullopt);
            const std::size_t before = countRuns();
            EXPECT_EQ(build(change.sdk, change.triple, cache), without);
            EXPECT_EQ(countRuns() - before, pass == 0 ? kStages : 0);
        }
    }
}

// Xcode mounts the toolchain in a folder of another name on every machine, so the libraries of one machine serve the others only while no folder is part of what finds them.
TEST_F(MetalToolchainTest, TakesTheLibrariesOfTheSameToolchainInAnotherFolder) {
    const std::filesystem::path cache = folder.getPath() / "cache";
    const std::string triple = "air64-apple-macos12.0";
    setVersions("compiler 1\nInstalledDir: /mnt/toolchain.first/bin", "sdk 1");
    const auto first = build("macosx", triple, cache);
    const std::size_t runs = countRuns();

    const std::filesystem::path moved = folder.getPath() / "moved";
    std::filesystem::copy(tools, moved);
    ASSERT_EQ(setenv("PATH", (moved.string() + ":" + path).c_str(), 1), 0);
    ASSERT_EQ(setenv("TOOLCHAIN", moved.c_str(), 1), 0);
    write("moved/xcrun", std::regex_replace(std::string(kXcrun), std::regex("/sdk/"), "/other/sdk/"));
    write("moved/version", "compiler 1\nInstalledDir: /mnt/toolchain.second/bin");
    EXPECT_EQ(build("macosx", triple, cache), first);
    EXPECT_EQ(ToolProcess::readFile(moved / "runs").size(), runs * std::string_view("run\n").size());

    write("moved/version", "compiler 2\nInstalledDir: /mnt/toolchain.second/bin");
    EXPECT_NE(build("macosx", triple, cache), first);
}

TEST_F(MetalToolchainTest, AdvisesToInstallTheToolchainOnlyWhereItIsMissing) {
    // clang-format off
    const auto failWith = [this](std::string_view script) -> std::string {
        write("tools/metal", script);
        try {
            build("macosx", "air64-apple-macos12.0", std::nullopt);
        } catch (const std::runtime_error& error) {
            return error.what();
        }
        return {};
    };
    // clang-format on
    constexpr std::string_view kAdvice = "xcodebuild -downloadComponent MetalToolchain";

    const std::string missing = failWith("#!/bin/sh\necho 'error: no metal here'\nexit 1\n");
    EXPECT_NE(missing.find("error: no metal here"), std::string::npos) << missing;
    EXPECT_NE(missing.find(kAdvice), std::string::npos) << missing;

    const std::string refused = failWith("#!/bin/sh\n[ \"$1\" = --version ] && exit 0\necho 'error: unused variable'\nexit 1\n");
    EXPECT_NE(refused.find("error: unused variable"), std::string::npos) << refused;
    EXPECT_EQ(refused.find(kAdvice), std::string::npos) << refused;
}

} // namespace haylen::shaderc::test
