#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>

#include <gtest/gtest.h>
#include <spdlog/async_logger.h>
#include <spdlog/sinks/sink.h>
#include <spdlog/spdlog.h>

#include "vtrace/core/Clock.hpp"
#include "vtrace/core/Logger.hpp"

namespace
{
struct TestLogFile
{
    std::filesystem::path path;

    ~TestLogFile()
    {
        std::error_code error;
        std::filesystem::remove(path, error);
    }
};

TEST(LoggerTest, AppliesSinkLevelsAndWritesQueuedMessagesOnShutdown)
{
    const TestLogFile logFile{"vtrace-logger-test-" + std::to_string(vtrace::core::Clock::NowNs()) + ".log"};
    {
        const vtrace::core::Logger logger(logFile.path.generic_string<spdlog::filename_t::value_type>());
        const auto activeLogger = std::dynamic_pointer_cast<spdlog::async_logger>(spdlog::default_logger());
        ASSERT_TRUE(activeLogger);
        const auto& sinkVector = activeLogger->sinks();
        ASSERT_EQ(sinkVector.size(), 2u);
        EXPECT_EQ(sinkVector[0]->level(), spdlog::level::info);
        EXPECT_EQ(sinkVector[1]->level(), spdlog::level::debug);

        spdlog::trace("below-file-level");
        spdlog::info("console-and-file");
        spdlog::debug("pending-file-only");
    }

    std::ifstream file(logFile.path);
    ASSERT_TRUE(file.is_open());
    const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    EXPECT_NE(text.find("console-and-file"), std::string::npos);
    EXPECT_NE(text.find("pending-file-only"), std::string::npos);
    EXPECT_EQ(text.find("below-file-level"), std::string::npos);
}
}  // 匿名命名空间
