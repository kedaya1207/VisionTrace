#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "vtrace/core/ChannelPipeline.hpp"
#include "vtrace/core/FrameMemoryPool.hpp"
#include "vtrace/core/PassThroughProcessor.hpp"

namespace
{
using namespace std::chrono_literals;
using vtrace::core::ChannelPipeline;
using vtrace::core::FrameLayout;
using vtrace::core::FrameMemoryPool;
using vtrace::core::IFrameProcessor;
using vtrace::core::IFrameSource;
using vtrace::core::PassThroughProcessor;
using vtrace::core::PixelFormat;
using vtrace::core::RenderPacket;
using vtrace::core::VideoFrame;

class ScriptedSource final : public IFrameSource
{
public:
    ScriptedSource(std::function<bool(FrameCallback)> start, std::function<void()> stop = {})
        : m_start(std::move(start)), m_stop(std::move(stop))
    {
    }

    bool Start(FrameCallback onFrame, vtrace::core::ChannelStats&) override
    {
        return m_start(std::move(onFrame));
    }

    void Stop() noexcept override
    {
        if (m_stop)
        {
            m_stop();
        }
    }

private:
    std::function<bool(FrameCallback)> m_start;
    std::function<void()> m_stop;
};

class ScriptedProcessor final : public IFrameProcessor
{
public:
    explicit ScriptedProcessor(std::function<void(std::size_t)> onProcess) : m_onProcess(std::move(onProcess))
    {
    }

    RenderPacket Process(VideoFrame&& videoFrame) override
    {
        m_onProcess(videoFrame.FrameId());
        return RenderPacket{std::move(videoFrame), {}};
    }

private:
    std::function<void(std::size_t)> m_onProcess;
};

std::optional<VideoFrame> MakePooledFrame(FrameMemoryPool& pool, const FrameLayout& layout, std::size_t id)
{
    auto block = pool.AcquireBlock();
    if (!block)
    {
        return std::nullopt;
    }
    block.get()[0] = static_cast<std::uint8_t>(id);
    return VideoFrame::BindBuffer(std::move(block), layout.totalBytes, layout, id, 0);
}

std::shared_ptr<const RenderPacket> WaitForFrame(ChannelPipeline& pipeline, std::size_t id)
{
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    do
    {
        auto snapshot = pipeline.LoadLatest();
        if (snapshot && snapshot->videoFrame.FrameId() == id)
        {
            return snapshot;
        }
        std::this_thread::sleep_for(1ms);
    } while (std::chrono::steady_clock::now() < deadline);
    return {};
}

struct StopCycle
{
    std::promise<void> enteringProcess;
    std::future<void> processingSignal = enteringProcess.get_future();
    std::promise<void> stoppingSource;
    std::shared_future<void> sourceStopSignal = stoppingSource.get_future().share();
    std::chrono::microseconds processingDelay{0};
};

class ChannelPipelineTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
        ASSERT_TRUE(layout.has_value());
        m_layout = std::move(*layout);
    }

    void ExpectStartupRollback(bool throwsOnStart)
    {
        const auto pool = FrameMemoryPool::Create(m_layout.totalBytes, 1);
        ASSERT_TRUE(pool);
        int starts = 0;
        int stops = 0;
        std::vector<std::size_t> processedIdVec;
        auto source = std::make_unique<ScriptedSource>([&](IFrameSource::FrameCallback onFrame)
        {
            if (++starts != 1)
            {
                return true;
            }
            auto frame = MakePooledFrame(*pool, m_layout, 1);
            if (!frame)
            {
                return false;
            }
            onFrame(std::move(*frame));
            if (throwsOnStart)
            {
                throw std::runtime_error("source startup failed");
            }
            return false;
        }, [&] { ++stops; });
        auto processor = std::make_unique<ScriptedProcessor>([&](std::size_t id) { processedIdVec.push_back(id); });
        ChannelPipeline pipeline(std::move(source), std::move(processor), 2);

        if (throwsOnStart)
        {
            EXPECT_THROW((void)pipeline.Start(), std::runtime_error);
        }
        else
        {
            EXPECT_FALSE(pipeline.Start());
        }
        EXPECT_EQ(stops, 1);
        EXPECT_EQ(processedIdVec, std::vector<std::size_t>{1});
        EXPECT_FALSE(pipeline.LoadLatest());
        EXPECT_TRUE(pool->AcquireBlock());

        ASSERT_TRUE(pipeline.Start());
        EXPECT_TRUE(pipeline.Stop());
        EXPECT_EQ(starts, 2);
        EXPECT_EQ(stops, 2);
    }

    FrameLayout m_layout{};
};

TEST_F(ChannelPipelineTest, PublishesLatestAndAccountsForEveryBorrowedFrameUnderBackpressure)
{
    constexpr int poolBlockCount = 4;
    const auto pool = FrameMemoryPool::Create(m_layout.totalBytes, poolBlockCount);
    ASSERT_TRUE(pool);
    std::promise<void> firstFrameEntered;
    auto enteredSignal = firstFrameEntered.get_future();
    std::promise<void> allowFirstToFinish;
    auto finishSignal = allowFirstToFinish.get_future();
    std::size_t borrowed = 0;
    bool processorTimedOut = false;
    std::vector<std::size_t> processedIdVec;

    auto source = std::make_unique<ScriptedSource>([&](IFrameSource::FrameCallback onFrame)
    {
        for (std::size_t id = 1; id <= 4; ++id)
        {
            auto frame = MakePooledFrame(*pool, m_layout, id);
            if (!frame)
            {
                allowFirstToFinish.set_value();
                return false;
            }
            ++borrowed;
            onFrame(std::move(*frame));
            if (id == 1 && enteredSignal.wait_for(5s) != std::future_status::ready)
            {
                allowFirstToFinish.set_value();
                return false;
            }
        }
        allowFirstToFinish.set_value();
        return true;
    });
    auto processor = std::make_unique<ScriptedProcessor>([&](std::size_t id)
    {
        if (id == 1)
        {
            firstFrameEntered.set_value();
            processorTimedOut = finishSignal.wait_for(5s) != std::future_status::ready;
        }
        std::this_thread::sleep_for(1ms);
        processedIdVec.push_back(id);
    });
    ChannelPipeline pipeline(std::move(source), std::move(processor), 2);

    EXPECT_FALSE(pipeline.LoadLatest());
    ASSERT_TRUE(pipeline.Start());
    auto latest = WaitForFrame(pipeline, 3);
    ASSERT_TRUE(latest);
    const auto stats = std::as_const(pipeline).GetStatsSnapshot();
    EXPECT_EQ(stats.queueDropCount, 1u);
    EXPECT_GT(stats.lastProcessingUs, 0u);

    ASSERT_TRUE(pipeline.Stop());
    EXPECT_FALSE(processorTimedOut);
    EXPECT_EQ(borrowed, 4u);
    const std::vector<std::size_t> expectedIdVec{1, 2, 3};
    EXPECT_EQ(processedIdVec, expectedIdVec);
    EXPECT_EQ(borrowed, processedIdVec.size() + stats.queueDropCount);
    EXPECT_FALSE(pipeline.LoadLatest());
    const auto plane = latest->videoFrame.GetPlaneView(0);
    ASSERT_TRUE(plane.has_value());
    EXPECT_EQ(plane->data[0], 3);
    latest.reset();

    std::vector<std::shared_ptr<std::uint8_t>> blockVec;
    for (int i = 0; i < poolBlockCount; ++i)
    {
        blockVec.push_back(pool->AcquireBlock());
        ASSERT_TRUE(blockVec.back());
    }
    EXPECT_FALSE(pool->AcquireBlock());
}

TEST_F(ChannelPipelineTest, StopsAndRestartsOneHundredTimesWhileTheProcessorIsBusy)
{
    const auto pool = FrameMemoryPool::Create(m_layout.totalBytes, 2);
    ASSERT_TRUE(pool);
    StopCycle cycle;
    std::thread captureThread;
    bool processorTimedOut = false;
    std::vector<std::size_t> processedIdVec;

    auto source = std::make_unique<ScriptedSource>([&](IFrameSource::FrameCallback onFrame)
    {
        auto first = MakePooledFrame(*pool, m_layout, 1);
        auto last = MakePooledFrame(*pool, m_layout, 2);
        if (!first || !last)
        {
            return false;
        }
        captureThread = std::thread([onFrame = std::move(onFrame), firstFrame = std::move(*first),
                                     lastFrame = std::move(*last), stopSignal = cycle.sourceStopSignal,
                                     callbackDelay = cycle.processingDelay + 20ms]() mutable
        {
            onFrame(std::move(firstFrame));
            stopSignal.wait();
            std::this_thread::sleep_for(callbackDelay);
            onFrame(std::move(lastFrame));
        });
        return true;
    }, [&]
    {
        if (captureThread.joinable())
        {
            cycle.stoppingSource.set_value();
            captureThread.join();
        }
    });
    auto processor = std::make_unique<ScriptedProcessor>([&](std::size_t id)
    {
        if (id == 1)
        {
            cycle.enteringProcess.set_value();
            processorTimedOut = cycle.sourceStopSignal.wait_for(5s) != std::future_status::ready;
            std::this_thread::sleep_for(cycle.processingDelay);
        }
        processedIdVec.push_back(id);
    });
    ChannelPipeline pipeline(std::move(source), std::move(processor), 2);

    std::mt19937 randomEngine(20261211u);
    std::uniform_int_distribution<int> delayUs(0, 2'000);
    const std::vector<std::size_t> expectedIdVec{1, 2};
    for (int round = 0; round < 100; ++round)
    {
        SCOPED_TRACE(round);
        cycle = StopCycle{};
        cycle.processingDelay = std::chrono::microseconds(delayUs(randomEngine));
        processorTimedOut = false;
        processedIdVec.clear();

        ASSERT_TRUE(pipeline.Start());
        ASSERT_EQ(cycle.processingSignal.wait_for(5s), std::future_status::ready);
        ASSERT_TRUE(pipeline.Stop());

        EXPECT_FALSE(processorTimedOut);
        EXPECT_FALSE(captureThread.joinable());
        EXPECT_EQ(processedIdVec, expectedIdVec);
        EXPECT_FALSE(pipeline.LoadLatest());
    }
    EXPECT_EQ(pipeline.GetStatsSnapshot().queueDropCount, 0u);
    const auto first = pool->AcquireBlock();
    const auto second = pool->AcquireBlock();
    EXPECT_TRUE(first);
    EXPECT_TRUE(second);
}

TEST_F(ChannelPipelineTest, RollsBackAndRestartsWhenTheSourceReturnsFalse)
{
    this->ExpectStartupRollback(false);
}

TEST_F(ChannelPipelineTest, RollsBackAndRestartsWhenTheSourceThrows)
{
    this->ExpectStartupRollback(true);
}

TEST_F(ChannelPipelineTest, StopsIdempotentlyAndJoinsOnDestruction)
{
    int starts = 0;
    int stops = 0;
    auto source = std::make_unique<ScriptedSource>([&](IFrameSource::FrameCallback)
    {
        ++starts;
        return true;
    }, [&] { ++stops; });
    {
        ChannelPipeline pipeline(std::move(source), std::make_unique<PassThroughProcessor>(), 2);
        EXPECT_TRUE(pipeline.Stop());
        ASSERT_TRUE(pipeline.Start());
        EXPECT_FALSE(pipeline.Start());
        EXPECT_TRUE(pipeline.Stop());
        EXPECT_TRUE(pipeline.Stop());
        ASSERT_TRUE(pipeline.Start());
    }
    EXPECT_EQ(starts, 2);
    EXPECT_EQ(stops, 2);
}
}  // namespace
