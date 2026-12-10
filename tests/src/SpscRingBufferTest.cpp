#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>

#include <gtest/gtest.h>

#include "vtrace/core/FrameMemoryPool.hpp"
#include "vtrace/core/SpscRingBuffer.hpp"
#include "vtrace/core/VideoFrame.hpp"

namespace
{
using vtrace::core::FrameLayout;
using vtrace::core::FrameMemoryPool;
using vtrace::core::PixelFormat;
using vtrace::core::SpscRingBuffer;
using vtrace::core::VideoFrame;

class TrackedValue
{
public:
    explicit TrackedValue(int& liveCount) noexcept : m_liveCount(liveCount)
    {
        ++m_liveCount;
    }

    TrackedValue(TrackedValue&& other) noexcept : TrackedValue(other.m_liveCount)
    {
    }

    ~TrackedValue() noexcept
    {
        --m_liveCount;
    }

private:
    int& m_liveCount;
};

struct TestFrame
{
    std::size_t id;
    std::size_t marker;
};

TEST(SpscRingBufferTest, RejectsInvalidCapacities)
{
    EXPECT_THROW(SpscRingBuffer<int>{0}, std::invalid_argument);
    EXPECT_THROW(SpscRingBuffer<int>{1}, std::invalid_argument);
    EXPECT_THROW(SpscRingBuffer<int>{3}, std::invalid_argument);
    EXPECT_THROW(SpscRingBuffer<int>{6}, std::invalid_argument);
    EXPECT_THROW(SpscRingBuffer<int>{(std::numeric_limits<std::size_t>::max)()}, std::invalid_argument);
}

TEST(SpscRingBufferTest, UsesEverySlotAndKeepsFifoAcrossWraparound)
{
    SpscRingBuffer<std::unique_ptr<int>> queue(4);
    EXPECT_EQ(queue.Capacity(), 4u);
    EXPECT_EQ(queue.Size(), 0u);
    EXPECT_FALSE(queue.TryPop().has_value());

    for (int id = 1; id <= 4; ++id)
    {
        ASSERT_TRUE(queue.TryPush(std::make_unique<int>(id)));
    }
    EXPECT_EQ(queue.Size(), queue.Capacity());

    auto pending = std::make_unique<int>(5);
    EXPECT_FALSE(queue.TryPush(std::move(pending)));
    ASSERT_TRUE(pending);
    EXPECT_EQ(*pending, 5);

    auto first = queue.TryPop();
    ASSERT_TRUE(first && *first);
    EXPECT_EQ(**first, 1);
    ASSERT_TRUE(queue.TryPush(std::move(pending)));
    EXPECT_FALSE(pending);
    EXPECT_FALSE(queue.TryPush(std::make_unique<int>(6)));

    for (int expected = 2; expected <= 5; ++expected)
    {
        auto result = queue.TryPop();
        ASSERT_TRUE(result && *result);
        EXPECT_EQ(**result, expected);
    }
    EXPECT_FALSE(queue.TryPop().has_value());
    EXPECT_EQ(queue.Size(), 0u);
}

TEST(SpscRingBufferTest, DestroysPoppedValuesAndCanBeClearedRepeatedly)
{
    int liveCount = 0;
    {
        SpscRingBuffer<TrackedValue> queue(2);
        for (int cycle = 0; cycle < 100; ++cycle)
        {
            SCOPED_TRACE(cycle);
            ASSERT_TRUE(queue.TryPush(TrackedValue(liveCount)));
            ASSERT_TRUE(queue.TryPush(TrackedValue(liveCount)));
            EXPECT_EQ(liveCount, 2);
            {
                auto popped = queue.TryPop();
                ASSERT_TRUE(popped.has_value());
                EXPECT_EQ(liveCount, 2);
            }
            EXPECT_EQ(liveCount, 1);
            queue.Clear();
            EXPECT_EQ(liveCount, 0);
            EXPECT_EQ(queue.Size(), 0u);
            EXPECT_FALSE(queue.TryPop().has_value());
        }
        ASSERT_TRUE(queue.TryPush(TrackedValue(liveCount)));
        EXPECT_EQ(liveCount, 1);
    }
    EXPECT_EQ(liveCount, 0);
}

TEST(SpscRingBufferTest, PreservesPooledFramesAcrossBackpressureAndPoolDestruction)
{
    const auto layout = FrameLayout::CalculateFrameLayout(1919, 1081, PixelFormat::NV12);
    ASSERT_TRUE(layout.has_value());
    auto pool = FrameMemoryPool::Create(layout->totalBytes, 3);
    ASSERT_TRUE(pool);
    SpscRingBuffer<VideoFrame> queue(2);

    std::weak_ptr<std::uint8_t> lastQueuedBlock;
    for (std::size_t id = 1; id <= 2; ++id)
    {
        auto block = pool->AcquireBlock();
        ASSERT_TRUE(block);
        block.get()[layout->totalBytes - 1] = static_cast<std::uint8_t>(id);
        lastQueuedBlock = block;
        auto frame = VideoFrame::BindBuffer(std::move(block), layout->totalBytes, *layout, id, 0);
        ASSERT_TRUE(frame.has_value());
        ASSERT_TRUE(queue.TryPush(std::move(*frame)));
    }

    auto thirdBlock = pool->AcquireBlock();
    ASSERT_TRUE(thirdBlock);
    const auto* thirdAddress = thirdBlock.get();
    auto rejected = VideoFrame::BindBuffer(std::move(thirdBlock), layout->totalBytes, *layout, 3, 0);
    ASSERT_TRUE(rejected.has_value());
    EXPECT_FALSE(pool->AcquireBlock());
    ASSERT_FALSE(queue.TryPush(std::move(*rejected)));
    EXPECT_TRUE(rejected->IsValid());
    EXPECT_EQ(rejected->FrameId(), 3u);
    rejected.reset();

    auto recycled = pool->AcquireBlock();
    ASSERT_TRUE(recycled);
    EXPECT_EQ(recycled.get(), thirdAddress);
    auto first = queue.TryPop();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->FrameId(), 1u);
    EXPECT_FALSE(pool->AcquireBlock());
    first.reset();
    auto released = pool->AcquireBlock();
    ASSERT_TRUE(released);

    pool.reset();
    ASSERT_FALSE(lastQueuedBlock.expired());
    auto second = queue.TryPop();
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->FrameId(), 2u);
    const auto uv = second->GetPlaneView(1);
    ASSERT_TRUE(uv.has_value());
    ASSERT_EQ(uv->strideBytes, 1920u);
    ASSERT_EQ(uv->rowCount, 541u);
    EXPECT_EQ(uv->data[uv->strideBytes * uv->rowCount - 1], 2);
    second.reset();
    EXPECT_TRUE(lastQueuedBlock.expired());
}

TEST(SpscRingBufferTest, TransfersFiveMillionFramesInOrderThroughBackpressure)
{
    constexpr std::size_t frameCount = 5'000'000;
    constexpr std::size_t markerMask = 0x5A5A5A5Au;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    SpscRingBuffer<TestFrame> queue(4);
    std::promise<void> firstFull;
    auto fullSignal = firstFull.get_future();

    std::thread producer([&]
    {
        bool reportedFull = false;
        for (std::size_t id = 0; id < frameCount; ++id)
        {
            TestFrame frame{id, id ^ markerMask};
            while (!queue.TryPush(std::move(frame)))
            {
                if (!reportedFull)
                {
                    firstFull.set_value();
                    reportedFull = true;
                }
                if (std::chrono::steady_clock::now() >= deadline)
                {
                    return;
                }
                std::this_thread::yield();
            }
        }
    });

    const bool reachedCapacity = fullSignal.wait_until(deadline) == std::future_status::ready;
    std::size_t received = 0;
    bool reportedCorruption = false;
    while (reachedCapacity && received < frameCount)
    {
        auto frame = queue.TryPop();
        if (!frame)
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                break;
            }
            std::this_thread::yield();
            continue;
        }

        if (!reportedCorruption && (frame->id != received || frame->marker != (received ^ markerMask)))
        {
            ADD_FAILURE() << "At frame " << received << ", received id " << frame->id << " and marker " << frame->marker;
            reportedCorruption = true;
        }
        ++received;
        if (received % 65'536 == 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    producer.join();
    EXPECT_TRUE(reachedCapacity);
    EXPECT_EQ(received, frameCount);
    EXPECT_EQ(queue.Size(), 0u);
    EXPECT_FALSE(queue.TryPop().has_value());
}
}  // namespace
