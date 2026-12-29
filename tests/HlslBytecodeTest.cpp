#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "haylen/shaderc/Package.hpp"
#include "haylen/shaderc/PackageReader.hpp"
#include "haylen/shaderc/PackageWriter.hpp"
#include "support/CompilerFixture.hpp"

namespace haylen::shaderc::test {

// Compiles a source into a package file, which gets its bytecode as a command of its own.
class HlslBytecodeTest : public CompilerFixture {
  protected:
    static constexpr std::string_view kSource = R"(@vs main_vs
layout(location = 0) in vec4 position;

void main() {
    gl_Position = position;
}
@end

@fs main_fs
layout(binding = 0) uniform tint_block {
    vec4 tint;
};
out vec4 color;

void main() {
#ifdef HAYLEN_LIT
    color = tint * 2.0;
#else
    color = tint;
#endif
}
@end

@feature lit HAYLEN_LIT
@program main main_vs main_fs
@variants main [lit]
)";

    std::filesystem::path writePackage() const {
        const std::filesystem::path path = folder.getPath() / "shader.shader";
        PackageWriter::save(PackageWriter::write(compile(kSource, {.targets = {Package::Target::Hlsl5, Package::Target::Wgsl}})), path);
        return path;
    }

    static std::size_t countFiles(const std::filesystem::path& cache) {
        std::size_t count = 0;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(cache)) {
            count += entry.is_regular_file() ? 1 : 0;
        }
        return count;
    }
};

#ifdef _WIN32

TEST_F(HlslBytecodeTest, GivesEverySourceOfHlslItsBytecodeAndChangesNothingElse) {
    const std::filesystem::path input = writePackage();
    Package package = PackageReader::read(compiler.addBytecode({.input = input}));

    std::size_t compiled = 0;
    for (Package::Source& source : package.sources) {
        if (source.target == Package::Target::Hlsl5) {
            ASSERT_GT(source.library.size(), 4U);
            EXPECT_EQ(std::string(source.library.begin(), source.library.begin() + 4), "DXBC");
            ++compiled;
        } else {
            EXPECT_TRUE(source.library.empty());
        }
        source.library.clear();
    }
    EXPECT_EQ(compiled, 3U);
    EXPECT_EQ(PackageWriter::write(package), PackageReader::readFile(input));
}

TEST_F(HlslBytecodeTest, KeepsTheBytecodeInTheStageCache) {
    const std::filesystem::path input = writePackage();
    const std::filesystem::path cache = folder.getPath() / "cache";

    // The cache holds the bytecode of each of the three stages and the whole package.
    const std::vector<std::uint8_t> first = compiler.addBytecode({.input = input, .cache = cache});
    EXPECT_EQ(countFiles(cache), 4U);
    EXPECT_EQ(compiler.addBytecode({.input = input, .cache = cache}), first);
    EXPECT_EQ(countFiles(cache), 4U);
    EXPECT_EQ(compiler.addBytecode({.input = input}), first);
}

TEST_F(HlslBytecodeTest, NamesTheProgramWhoseHlslTheCompilerRefuses) {
    const std::filesystem::path path = writePackage();
    Package package = PackageReader::load(path);
    for (Package::Source& source : package.sources) {
        if (source.target == Package::Target::Hlsl5) {
            source.code = PackedCode("float4 main( {");
        }
    }
    PackageWriter::save(PackageWriter::write(package), path);

    try {
        static_cast<void>(compiler.addBytecode({.input = path}));
        FAIL() << "The HLSL compiled.";
    } catch (const std::runtime_error& error) {
        const std::string message = error.what();
        EXPECT_NE(message.find("The HLSL of the program \"main\" does not compile with the profile \"vs_5_0\"."), std::string::npos) << message;
        EXPECT_NE(message.find("syntax error"), std::string::npos) << message;
    }
}

#else

TEST_F(HlslBytecodeTest, SaysThatOnlyWindowsMakesTheBytecode) {
    try {
        static_cast<void>(compiler.addBytecode({.input = writePackage()}));
        FAIL() << "The HLSL compiled.";
    } catch (const std::runtime_error& error) {
        EXPECT_STREQ(error.what(), "The bytecode of HLSL compiles only on Windows, whose system holds the shader compiler of Direct3D.");
    }
}

#endif

} // namespace haylen::shaderc::test
