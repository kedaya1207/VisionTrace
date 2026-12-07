#include <chrono>

#include <gtest/gtest.h>

#include "vtrace/core/Clock.hpp"

namespace
{
TEST(ClockTest, ReturnsSteadyClockTimeInNanoseconds)
{
    const auto before = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const auto first = vtrace::core::Clock::NowNs();
    const auto second = vtrace::core::Clock::NowNs();
    const auto after = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();

    EXPECT_LE(before, first);
    EXPECT_LE(first, second);
    EXPECT_LE(second, after);
}
}  // 匿名命名空间
