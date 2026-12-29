#include <cstdint>
#include <filesystem>
#include <format>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "haylen/shaderc/CommandLine.hpp"
#include "haylen/shaderc/PackageReader.hpp"
#include "support/TemporaryFolder.hpp"

namespace haylen::shaderc::test {

class CommandLineTest : public ::testing::Test {
  protected:
    static constexpr std::string_view kSource = R"(@vs main_vs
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
)";

    TemporaryFolder folder;
    std::ostringstream out;
    std::ostringstream err;

    int run(const std::vector<std::string>& arguments) {
        const std::vector<std::string_view> views(arguments.begin(), arguments.end());
        return CommandLine::run(views, out, err);
    }

    std::string path(std::string_view name) const {
        return (folder.getPath() / name).string();
    }
};

TEST_F(CommandLineTest, ShowsTheUsage) {
    EXPECT_EQ(run({"--help"}), CommandLine::kSuccess);
    EXPECT_TRUE(out.str().starts_with("Usage: haylen-shaderc <input.glsl> --output <file.shader> [options]")) << out.str();
    EXPECT_NE(out.str().find("\"msl-ios-simulator\""), std::string::npos);
}

TEST_F(CommandLineTest, ShowsTheVersionAndTheDigestOfTheSources) {
    EXPECT_EQ(run({"--version"}), CommandLine::kSuccess);

    const std::string expected = std::string("haylen-shaderc ") + HAYLEN_SHADERC_VERSION + "\nDigest of the sources: ";
    const std::string shown = out.str();
    ASSERT_TRUE(shown.starts_with(expected)) << shown;
    const std::string digest = shown.substr(expected.size());
    EXPECT_EQ(digest.size(), 65U) << shown;
    EXPECT_EQ(digest.find_first_not_of("0123456789abcdef"), 64U) << shown;
}

TEST_F(CommandLineTest, WritesThePackage) {
    const std::string input = folder.write("main.glsl", kSource).string();

    EXPECT_EQ(run({input, "--output", path("main.shader"), "--target", "wgsl", "--target", "glsl430"}), CommandLine::kSuccess) << err.str();
    EXPECT_EQ(err.str(), "");
    EXPECT_EQ(out.str(), "");
    const Package package = PackageReader::load(path("main.shader"));
    EXPECT_EQ(package.name, "main");
    ASSERT_EQ(package.programs.size(), 1U);
    EXPECT_EQ(package.programs[0].targets.size(), 2U);
}

// The program runs in the folder of the file, as the first example of the guide of the language does.
TEST_F(CommandLineTest, TakesAFileOfTheCurrentFolder) {
    folder.write("main.glsl", kSource);
    const std::filesystem::path before = std::filesystem::current_path();
    std::filesystem::current_path(folder.getPath());
    const int status = run({"main.glsl", "--output", "main.shader", "--target", "wgsl"});
    std::filesystem::current_path(before);
    EXPECT_EQ(status, CommandLine::kSuccess) << err.str();
    EXPECT_EQ(PackageReader::read(PackageReader::readFile(path("main.shader"))).name, "main");
}

TEST_F(CommandLineTest, CompilesTheVariantsThatTheSourceDeclares) {
    const std::string input = folder.write("main.glsl", std::string(kSource) + "@feature lit HAYLEN_LIT\n@feature batch HAYLEN_BATCH HAYLEN_LIT\n@variants main [lit|batch]\n").string();

    EXPECT_EQ(run({input, "--output", path("main.shader")}), CommandLine::kSuccess) << err.str();
    const Package package = PackageReader::load(path("main.shader"));
    std::vector<std::string> names;
    for (const Package::Program& program : package.programs) {
        names.push_back(program.name);
    }
    EXPECT_EQ(names, (std::vector<std::string>{"main", "main_lit", "main_batch"}));
}

TEST_F(CommandLineTest, LeavesOutTheVariantsOfTheFeaturesItNames) {
    const std::string input = folder.write("main.glsl", std::string(kSource) + "@feature lit HAYLEN_LIT\n@feature batch HAYLEN_BATCH HAYLEN_LIT\n@variants main [lit|batch]\n").string();

    EXPECT_EQ(run({input, "--output", path("main.shader"), "--without", "batch"}), CommandLine::kSuccess) << err.str();
    const Package package = PackageReader::load(path("main.shader"));
    std::vector<std::string> names;
    for (const Package::Program& program : package.programs) {
        names.push_back(program.name);
    }
    EXPECT_EQ(names, (std::vector<std::string>{"main", "main_lit"}));
}

TEST_F(CommandLineTest, ReportsCompileErrors) {
    const std::string input = folder.write("main.glsl", "@vs main_vs\n@end\n@fs main_fs\n@end\n@program main main_vs other_fs\n").string();

    EXPECT_EQ(run({input, "--output", path("main.shader")}), CommandLine::kCompileFailed);
    EXPECT_EQ(err.str(), std::filesystem::path(input).lexically_normal().generic_string() + ":5:23: error: There is no stage named \"other_fs\".\n");
    EXPECT_FALSE(std::filesystem::exists(path("main.shader")));
}

TEST_F(CommandLineTest, ReportsInputsThatCannotBeRead) {
    EXPECT_EQ(run({path("missing.glsl"), "--output", path("main.shader")}), CommandLine::kCompileFailed);
    EXPECT_EQ(err.str(), std::filesystem::path(path("missing.glsl")).generic_string() + ": error: The file cannot be read.\n");
}

TEST_F(CommandLineTest, TellsWhenTheLastDayFillsTheCache) {
    const std::string input = folder.write("main.glsl", kSource).string();
    const std::string used = folder.write("cache/stage", "").string();
    const std::vector<std::string> arguments = {input, "--output", path("main.shader"), "--target", "wgsl", "--cache", path("cache"), "--cache-size", "1"};
    EXPECT_EQ(run(arguments), CommandLine::kSuccess) << err.str();
    EXPECT_EQ(err.str(), "");

    // The file claims its size without writing a byte, and a compilation of today made it.
    std::filesystem::resize_file(used, (std::uintmax_t{1} << 30U) + 1);
    folder.write("main.glsl", std::string(kSource) + "@program again main_vs main_fs\n");
    EXPECT_EQ(run(arguments), CommandLine::kSuccess) << err.str();
    EXPECT_EQ(err.str(), std::format("haylen-shaderc: The cache folder \"{}\" takes 2 GiB, more than its 1 GiB, because the compilations of the last day used all of it. Give it more room with \"--cache-size\".\n", std::filesystem::path(path("cache")).generic_string()));
    EXPECT_TRUE(std::filesystem::exists(used));
}

TEST_F(CommandLineTest, RejectsWrongArguments) {
    const std::string input = folder.write("main.glsl", kSource).string();
    const std::string output = path("main.shader");
    const std::vector<std::pair<std::vector<std::string>, std::string>> cases = {
        {{"--output", output}, "The command needs an input file, such as \"haylen-shaderc sprite.glsl --output sprite.shader\"."}, {{input}, "The command needs the package to write, which \"--output\" names."}, {{input, "--output"}, "The option \"--output\" needs a value after it."}, {{input, "--output", output, "--output", output}, "The option \"--output\" is given twice."}, {{input, input, "--output", output}, std::format("The command takes one input file, but it is given \"{}\" and \"{}\".", std::filesystem::path(input).generic_string(), input)}, {{input, "--output", output, "--cache", output, "--cache", output}, "The option \"--cache\" is given twice."}, {{input, "--output", output, "--cache", output, "--cache-size", "2", "--cache-size", "2"}, "The option \"--cache-size\" is given twice."}, {{input, "--output", output, "--cache", output, "--cache-size", "0"}, "The cache size \"0\" is no whole number of GiB from 1 to 1024."}, {{input, "--output", output, "--cache", output, "--cache-size", "2GB"}, "The cache size \"2GB\" is no whole number of GiB from 1 to 1024."}, {{input, "--output", output, "--cache-size", "2"}, "The option \"--cache-size\" needs the folder that \"--cache\" names."}, {{input, "--output", output, "--optimize"}, "The option \"--optimize\" does not exist."}, {{input, "--output", output, "--source-map", "--source-map"}, "The option \"--source-map\" is given twice."}, {{input, "--output", output, "--fast-compression", "--fast-compression"}, "The option \"--fast-compression\" is given twice."}, {{input, "--output", output, "--target", "hlsl6"}, "The target \"hlsl6\" does not exist. The targets are \"msl-macos\", \"msl-ios\", \"msl-ios-simulator\", \"hlsl5\", \"dxil\", \"glsl430\", \"glsl300es\", \"glsl310es\", \"wgsl\" and \"spirv\"."}, {{input, "--output", output, "--target", "wgsl", "--target", "wgsl"}, "The target \"wgsl\" is given twice."}, {{input, "--output", output, "--without"}, "The option \"--without\" needs a value after it."}, {{input, "--output", output, "--without", "lit", "--without", "lit"}, "The feature \"lit\" is left out twice."}, {{input, "--output", output, "--metal-library", "msl-macos"}, "The Metal library \"msl-macos\" names no target, SDK and triple. Write it as \"--metal-library msl-macos=macosx,air64-apple-macos12.0\"."}, {{input, "--output", output, "--metal-library", "metal=macosx,air64"}, "The target \"metal\" does not exist. The targets are \"msl-macos\", \"msl-ios\", \"msl-ios-simulator\", \"hlsl5\", \"dxil\", \"glsl430\", \"glsl300es\", \"glsl310es\", \"wgsl\" and \"spirv\"."}, {{input, "--output", output, "--metal-library", "wgsl=macosx,air64"}, "The target \"wgsl\" has no Metal libraries. Only the targets \"msl-macos\", \"msl-ios\" and \"msl-ios-simulator\" compile them."}, {{input, "--output", output, "--target", "wgsl", "--metal-library", "msl-macos=macosx,air64"}, "The Metal library of the target \"msl-macos\" needs that target among the targets that compile."}, {{output, "--output", output, "--hlsl-bytecode", "--hlsl-bytecode"}, "The option \"--hlsl-bytecode\" is given twice."}, {{output, "--output", output, "--hlsl-bytecode", "--target", "hlsl5"}, "The option \"--hlsl-bytecode\" takes a package that was compiled before, so give \"--target\" to the command that compiles its source."},
    };

    for (const auto& [arguments, message] : cases) {
        err.str("");
        EXPECT_EQ(run(arguments), CommandLine::kBadArguments) << message;
        EXPECT_EQ(err.str(), "haylen-shaderc: error: " + message + "\nRun \"haylen-shaderc --help\" to see how to use it.\n");
    }
    EXPECT_FALSE(std::filesystem::exists(output));
}

} // namespace haylen::shaderc::test
