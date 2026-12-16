#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>

#include <gtest/gtest.h>

#include "vtrace/core/VirtualCameraSource.hpp"

namespace
{
using namespace std::chrono_literals;
using vtrace::core::ChannelStats;
using vtrace::core::FrameLayout;
using vtrace::core::FrameMemoryPool;
using vtrace::core::PixelFormat;
using vtrace::core::VideoFrame;
using vtrace::core::VirtualCameraSource;
using Config = VirtualCameraSource::VirtualCameraConfig;

constexpr Config g_smallConfig{64, 2, PixelFormat::Gray8, 60};

TEST(VirtualCameraSourceTest, StopsImmediatelyOneHundredTimesAndStillDeliversFrames)
{
    const auto pool = FrameMemoryPool::Create(128, 1);
    ASSERT_TRUE(pool);
    ChannelStats stats;
    std::promise<std::optional<VideoFrame>> delivered;
    auto firstFrame = delivered.get_future();
    VirtualCameraSource source(g_smallConfig, pool);
    source.Stop();
    EXPECT_FALSE(source.Start({}, stats));
    for (int cycle = 0; cycle < 100; ++cycle)
    {
        ASSERT_TRUE(source.Start([](VideoFrame&&) {}, stats)) << cycle;
        source.Stop();
        ASSERT_TRUE(pool->AcquireBlock()) << cycle;
    }

    ASSERT_TRUE(source.Start([&](VideoFrame&& frame) { delivered.set_value(std::move(frame)); }, stats));
    EXPECT_FALSE(source.Start([](VideoFrame&&) {}, stats));
    ASSERT_EQ(firstFrame.wait_for(5s), std::future_status::ready);
    source.Stop();
    source.Stop();
    EXPECT_TRUE(firstFrame.get());
    EXPECT_TRUE(pool->AcquireBlock());
}

TEST(VirtualCameraSourceTest, JoinsFailedWorkerBeforeRestarting)
{
    const auto pool = FrameMemoryPool::Create(128, 1);
    ASSERT_TRUE(pool);
    ChannelStats stats;
    std::promise<void> workerExited;
    auto exited = workerExited.get_future();
    std::promise<std::optional<VideoFrame>> delivered;
    auto nextFrame = delivered.get_future();
    VirtualCameraSource source(g_smallConfig, pool);
    ASSERT_TRUE(source.Start([&](VideoFrame&&)
    {
        workerExited.set_value_at_thread_exit();
        throw std::runtime_error("simulated callback failure");
    }, stats));

    ASSERT_EQ(exited.wait_for(5s), std::future_status::ready);
    source.Stop();
    ASSERT_TRUE(pool->AcquireBlock());
    ASSERT_TRUE(source.Start([&](VideoFrame&& frame) { delivered.set_value(std::move(frame)); }, stats));
    ASSERT_EQ(nextFrame.wait_for(5s), std::future_status::ready);
    source.Stop();
    EXPECT_TRUE(nextFrame.get());
}

TEST(VirtualCameraSourceTest, CountsPoolDropsAndResumesAfterTheOnlyBlockIsReturned)
{
    const auto pool = FrameMemoryPool::Create(128, 1);
    ASSERT_TRUE(pool);
    auto held = pool->AcquireBlock();
    ASSERT_TRUE(held);
    ChannelStats stats;
    std::atomic<unsigned> callbacks{0};
    VirtualCameraSource source(g_smallConfig, pool);
    ASSERT_TRUE(source.Start([&](VideoFrame&&) { ++callbacks; }, stats));

    auto deadline = std::chrono::steady_clock::now() + 5s;
    while (stats.GetSnapshot().poolDropCount == 0 && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_GT(stats.GetSnapshot().poolDropCount, 0u);
    EXPECT_EQ(callbacks.load(), 0u);
    held.reset();
    deadline = std::chrono::steady_clock::now() + 5s;
    while (callbacks.load() == 0 && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(1ms);
    }
    source.Stop();
    const auto snapshot = stats.GetSnapshot();
    EXPECT_GT(callbacks.load(), 0u);
    EXPECT_EQ(snapshot.captureAttemptCount, snapshot.poolDropCount + callbacks.load());
    EXPECT_EQ(snapshot.queueDropCount, 0u);
    EXPECT_TRUE(pool->AcquireBlock());
}

void CheckFrameAfterDestruction(const Config& config)
{
    const auto layout = FrameLayout::CalculateFrameLayout(config.width, config.height, config.format);
    ASSERT_TRUE(layout);
    std::promise<std::optional<VideoFrame>> delivered;
    auto result = delivered.get_future();
    ChannelStats stats;
    {
        const auto pool = FrameMemoryPool::Create(layout->totalBytes, 1);
        ASSERT_TRUE(pool);
        auto block = pool->AcquireBlock();
        ASSERT_TRUE(block);
        std::fill_n(block.get(), pool->BlockSize(), std::uint8_t{0xCD});
        block.reset();

        // The future retains the only block across source and pool destruction.
        VirtualCameraSource source(config, pool);
        ASSERT_TRUE(source.Start([&](VideoFrame&& frame) { delivered.set_value(std::move(frame)); }, stats));
        ASSERT_EQ(result.wait_for(5s), std::future_status::ready);
    }

    const auto captured = result.get();
    ASSERT_TRUE(captured);
    const auto& frame = *captured;
    ASSERT_TRUE(frame.IsValid());
    EXPECT_EQ(frame.Format(), config.format);
    EXPECT_EQ(frame.Width(), config.width);
    EXPECT_EQ(frame.Height(), config.height);
    EXPECT_GT(frame.FrameId(), 0u);
    const bool nv12 = config.format == PixelFormat::NV12;
    ASSERT_EQ(frame.PlaneCount(), nv12 ? 2 : 1);
    const auto yPlane = frame.GetPlaneView(0);
    ASSERT_TRUE(yPlane);
    ASSERT_EQ(yPlane->rowCount, config.height);
    ASSERT_EQ(yPlane->strideBytes, 1920u);
    for (std::size_t row = 0; row < config.height; ++row)
    {
        const auto* data = yPlane->data + row * yPlane->strideBytes;
        const auto last = data[config.width - 1];
        ASSERT_TRUE(nv12 ? (last == 81 || last == 41) : (last == 32 || last == 224)) << row;
        for (std::size_t x = config.width; x < yPlane->strideBytes; ++x)
        {
            ASSERT_EQ(data[x], 0xCD) << row;
        }
    }
    if (nv12)
    {
        const auto uvPlane = frame.GetPlaneView(1);
        ASSERT_TRUE(uvPlane);
        ASSERT_EQ(uvPlane->rowCount, 541u);
        ASSERT_EQ(uvPlane->strideBytes, 1920u);
        const auto* lastPair = uvPlane->data + 540 * uvPlane->strideBytes + 1918;
        const bool red = yPlane->data[1080 * yPlane->strideBytes + 1918] == 81;
        EXPECT_EQ(lastPair[0], red ? 90 : 240);
        EXPECT_EQ(lastPair[1], red ? 240 : 110);
    }
}

TEST(VirtualCameraSourceTest, Gray8PreservesPaddingAndOutlivesItsPool)
{
    CheckFrameAfterDestruction({1918, 1080, PixelFormat::Gray8, 60});
}

TEST(VirtualCameraSourceTest, OddNv12WritesLastChromaPairAndPreservesLumaPadding)
{
    CheckFrameAfterDestruction({1919, 1081, PixelFormat::NV12, 60});
}
} // namespace
