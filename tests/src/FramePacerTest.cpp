#include <chrono>
#include <future>
#include <thread>
#include <stdexcept>

#include <gtest/gtest.h>

#include "vtrace/core/FramePacer.hpp"

namespace
{
using namespace std::chrono_literals;
using vtrace::core::FramePacer;

TEST(FramePacerTest, RejectsNonPositiveFrameRates)
{
    EXPECT_THROW((void)FramePacer(0), std::invalid_argument);
    EXPECT_THROW((void)FramePacer(-1), std::invalid_argument);
}

TEST(FramePacerTest, InterruptBeforeFirstWaitRemainsEffective)
{
    FramePacer pacer(60);
    pacer.Interrupt();
    pacer.Interrupt();
    EXPECT_FALSE(pacer.WaitNext());
    EXPECT_FALSE(pacer.WaitNext());
}

TEST(FramePacerTest, InterruptWakesPendingOneSecondWait)
{
    FramePacer pacer(1);
    std::promise<void> enteringWait;
    auto entered = enteringWait.get_future();
    auto tick = std::async(std::launch::async, [&]
    {
        enteringWait.set_value();
        return pacer.WaitNext();
    });

    ASSERT_EQ(entered.wait_for(5s), std::future_status::ready);
    EXPECT_EQ(tick.wait_for(50ms), std::future_status::timeout);
    pacer.Interrupt();
    EXPECT_EQ(tick.wait_for(500ms), std::future_status::ready);
    EXPECT_FALSE(tick.get());
}

TEST(FramePacerTest, ReleasesTimerAndEventAfterOneHundredCycles)
{
    // Warm up the Win32 and sanitizer paths before sampling the process.
    FramePacer(60).Interrupt();
#ifdef TRACY_ENABLE
    // Tracy starts background workers and opens process handles asynchronously.
    std::this_thread::sleep_for(250ms);
#endif
    DWORD before = 0;
    DWORD after = 0;
    ASSERT_NE(::GetProcessHandleCount(::GetCurrentProcess(), &before), FALSE);
    for (int cycle = 0; cycle < 100; ++cycle)
    {
        FramePacer pacer(60);
        pacer.Interrupt();
    }
    ASSERT_NE(::GetProcessHandleCount(::GetCurrentProcess(), &after), FALSE);
    EXPECT_EQ(after, before);
}
} // namespace
