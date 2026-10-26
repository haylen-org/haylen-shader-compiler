#include <array>
#include <filesystem>
#include <format>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "ToolProcess.hpp"
#include "support/TemporaryFolder.hpp"

namespace haylen::shaderc::test {

// Runs CMake as the tool, which every machine that builds the compiler has on its path.
class ToolProcessTest : public ::testing::Test {
  protected:
    TemporaryFolder folder;
};

TEST_F(ToolProcessTest, KeepsTheOutputAndPassesEveryArgumentAsItIs) {
    const std::string argument = R"(a "quoted" 'word', a $HOME, a \ and a\\" end\)";
    const std::filesystem::path log = folder.getPath() / "echo.log";

    ASSERT_TRUE(ToolProcess::run({"cmake", "-E", "echo", argument}, log));
    EXPECT_EQ(ToolProcess::readLog(log), argument);
}

TEST_F(ToolProcessTest, ReportsAToolThatFails) {
    const std::filesystem::path log = folder.getPath() / "false.log";

    EXPECT_FALSE(ToolProcess::run({"cmake", "-E", "false"}, log));
}

TEST_F(ToolProcessTest, WritesWhyAToolCannotStartIntoTheLog) {
    const std::filesystem::path log = folder.getPath() / "missing.log";

    EXPECT_FALSE(ToolProcess::run({"haylen-shaderc-missing-tool"}, log));
    EXPECT_NE(ToolProcess::readLog(log).find(R"(The tool "haylen-shaderc-missing-tool" cannot start)"), std::string::npos);
}

// Each tool ends only once every one of them runs, so tools that ran one at a time would fail.
TEST_F(ToolProcessTest, RunsTheToolsOfSeveralThreadsAtTheSameTime) {
    constexpr std::size_t kTools = 4;
    const std::filesystem::path script = std::filesystem::path(HAYLEN_SHADERC_TEST_DATA) / "tools" / "meet.cmake";
    const std::filesystem::path meeting = folder.getPath() / "meeting";
    std::filesystem::create_directories(meeting);

    std::array<bool, kTools> succeeded{};
    std::vector<std::thread> threads;
    for (std::size_t index = 0; index < kTools; ++index) {
        // clang-format off
        threads.emplace_back([&, index] {
            const std::filesystem::path log = folder.getPath() / std::format("meet-{}.log", index);
            succeeded[index] = ToolProcess::run({"cmake", std::format("-DFOLDER={}", meeting.generic_string()), std::format("-DNAME={}", index), std::format("-DCOUNT={}", kTools), "-P", script.generic_string()}, log);
        });
        // clang-format on
    }
    for (std::thread& thread : threads) {
        thread.join();
    }

    for (std::size_t index = 0; index < kTools; ++index) {
        EXPECT_TRUE(succeeded[index]) << ToolProcess::readLog(folder.getPath() / std::format("meet-{}.log", index));
    }
}

} // namespace haylen::shaderc::test
