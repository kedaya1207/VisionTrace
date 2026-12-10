#include <atomic>
#include <cstdint>
#include <future>
#include <limits>
#include <thread>
#include <utility>

#include <gtest/gtest.h>

#include "vtrace/core/FrameMemoryPool.hpp"
#include "vtrace/core/VideoFrame.hpp"

namespace
{
using vtrace::core::FrameLayout;
using vtrace::core::FrameMemoryPool;
using vtrace::core::PixelFormat;
using vtrace::core::VideoFrame;

TEST(FrameMemoryPoolTest, RejectsInvalidConfiguration)
{
    EXPECT_FALSE(FrameMemoryPool::Create(0, 2));
    EXPECT_FALSE(FrameMemoryPool::Create(128, 0));
    EXPECT_FALSE(FrameMemoryPool::Create(128, -1));
    EXPECT_FALSE(FrameMemoryPool::Create(128, 2, 0));
    EXPECT_FALSE(FrameMemoryPool::Create(128, 2, -64));
    EXPECT_FALSE(FrameMemoryPool::Create(128, 2, 3));
    EXPECT_FALSE(FrameMemoryPool::Create((std::numeric_limits<std::size_t>::max)(), 1));
}

TEST(FrameMemoryPoolTest, PreallocatesAlignedBlocksAndReturnsEmptyWhenExhausted)
{
    constexpr int alignment = 128;
    const auto pool = FrameMemoryPool::Create(130, 2, alignment);
    ASSERT_TRUE(pool);

    const auto first = pool->AcquireBlock();
    const auto second = pool->AcquireBlock();
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_NE(first.get(), second.get());
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(first.get()) % alignment, 0u);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(second.get()) % alignment, 0u);

    for (int i = 0; i < 64; ++i)
    {
        ASSERT_FALSE(pool->AcquireBlock());
    }
}

TEST(FrameMemoryPoolTest, RecyclesOnlyAfterTheLastReferenceIsReleased)
{
    const auto pool = FrameMemoryPool::Create(128, 1);
    ASSERT_TRUE(pool);
    auto borrowed = pool->AcquireBlock();
    ASSERT_TRUE(borrowed);

    const auto* address = borrowed.get();
    auto copy = borrowed;
    borrowed.reset();
    EXPECT_FALSE(pool->AcquireBlock());

    auto released = std::async(std::launch::async, [block = std::move(copy)]() mutable
    {
        block.reset();
    });
    released.get();

    const auto recycled = pool->AcquireBlock();
    ASSERT_TRUE(recycled);
    EXPECT_EQ(recycled.get(), address);
    EXPECT_FALSE(pool->AcquireBlock());
}

TEST(FrameMemoryPoolTest, OnlyOneThreadAcquiresTheLastBlock)
{
    const auto pool = FrameMemoryPool::Create(128, 1);
    ASSERT_TRUE(pool);

    std::atomic<bool> ready{false};
    std::atomic<bool> start{false};
    auto competing = std::async(std::launch::async, [&]
    {
        ready.store(true, std::memory_order_release);
        while (!start.load(std::memory_order_acquire))
        {
            std::this_thread::yield();
        }
        return pool->AcquireBlock();
    });

    while (!ready.load(std::memory_order_acquire))
    {
        std::this_thread::yield();
    }
    start.store(true, std::memory_order_release);

    const auto first = pool->AcquireBlock();
    const auto second = competing.get();
    EXPECT_NE(static_cast<bool>(first), static_cast<bool>(second));
    EXPECT_FALSE(pool->AcquireBlock());
}

TEST(FrameMemoryPoolTest, KeepsVideoFrameAliveAfterPoolDestruction)
{
    const auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
    ASSERT_TRUE(layout.has_value());
    ASSERT_EQ(layout->totalBytes, 128u);

    auto pool = FrameMemoryPool::Create(layout->totalBytes, 2);
    ASSERT_TRUE(pool);
    auto borrowed = pool->AcquireBlock();
    ASSERT_TRUE(borrowed);
    borrowed.get()[64] = 42;

    auto frame = VideoFrame::BindBuffer(borrowed, layout->totalBytes, *layout, 0, 0);
    ASSERT_TRUE(frame.has_value());
    const std::weak_ptr<FrameMemoryPool> poolObserver = pool;
    const std::weak_ptr<std::uint8_t> blockObserver = borrowed;
    borrowed.reset();
    pool.reset();

    EXPECT_TRUE(poolObserver.expired());
    ASSERT_FALSE(blockObserver.expired());
    const auto plane = frame->GetPlaneView(0);
    ASSERT_TRUE(plane.has_value());
    ASSERT_EQ(plane->strideBytes, 64u);
    EXPECT_EQ(plane->data[plane->strideBytes], 42);

    frame.reset();
    EXPECT_TRUE(blockObserver.expired());
}
}  // 匿名命名空间
