#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <thread>
#include <utility>

#include <gtest/gtest.h>

#include "vtrace/core/DisplaySlot.hpp"
#include "vtrace/core/FrameMemoryPool.hpp"

namespace
{
using vtrace::core::DisplaySlot;
using vtrace::core::FrameLayout;
using vtrace::core::FrameMemoryPool;
using vtrace::core::PixelFormat;
using vtrace::core::RenderPacket;
using vtrace::core::VideoFrame;

class DisplaySlotTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
        ASSERT_TRUE(layout.has_value());
        m_layout = std::move(*layout);
    }

    std::optional<RenderPacket> BindPacket(std::shared_ptr<std::uint8_t> block, std::size_t frameId) const
    {
        if (!block)
        {
            return std::nullopt;
        }
        block.get()[0] = static_cast<std::uint8_t>(frameId);
        auto frame = VideoFrame::BindBuffer(std::move(block), m_layout.totalBytes, m_layout, frameId, static_cast<std::int64_t>(frameId));
        if (!frame)
        {
            return std::nullopt;
        }
        return RenderPacket{std::move(*frame), {}};
    }

    void ExpectReleaseOutsideLock(std::optional<RenderPacket> replacement)
    {
        using namespace std::chrono_literals;

        std::promise<void> releaseStarted;
        auto releaseSignal = releaseStarted.get_future();
        std::promise<std::shared_ptr<const RenderPacket>> readerResult;
        auto observed = readerResult.get_future();
        bool readCompletedDuringRelease = false;
        DisplaySlot slot;
        auto block = std::shared_ptr<std::uint8_t>(new std::uint8_t[m_layout.totalBytes], [&](std::uint8_t* data)
        {
            releaseStarted.set_value();
            readCompletedDuringRelease = observed.wait_for(2s) == std::future_status::ready;
            delete[] data;
        });
        auto original = this->BindPacket(std::move(block), 1);
        ASSERT_TRUE(original.has_value());
        slot.Publish(std::move(*original));

        std::thread reader([&]
        {
            if (releaseSignal.wait_for(5s) == std::future_status::ready)
            {
                readerResult.set_value(slot.LoadLatest());
            }
        });

        const auto expectedId = replacement ? std::optional<std::size_t>{replacement->videoFrame.FrameId()} : std::nullopt;
        if (replacement)
        {
            slot.Publish(std::move(*replacement));
        }
        else
        {
            slot.Clear();
        }
        reader.join();

        ASSERT_TRUE(readCompletedDuringRelease);
        const auto snapshot = observed.get();
        if (expectedId)
        {
            ASSERT_TRUE(snapshot);
            EXPECT_EQ(snapshot->videoFrame.FrameId(), *expectedId);
        }
        else
        {
            EXPECT_FALSE(snapshot);
        }
    }

    FrameLayout m_layout{};
};

TEST_F(DisplaySlotTest, CountsOnlyUnreadReplacementsRegardlessOfFrameIdGaps)
{
    DisplaySlot slot;
    auto pool = FrameMemoryPool::Create(m_layout.totalBytes, 3);
    ASSERT_TRUE(pool);
    auto publish = [&](std::size_t id)
    {
        auto frame = this->BindPacket(pool->AcquireBlock(), id);
        ASSERT_TRUE(frame);
        slot.Publish(std::move(*frame));
    };
    publish(1);
    ASSERT_TRUE(slot.LoadLatest());
    publish(42);
    EXPECT_EQ(slot.Overwrites(), 0u);
    publish(49);
    ASSERT_TRUE(slot.LoadLatest());
    ASSERT_TRUE(slot.LoadLatest());
    publish(50);
    slot.Clear();
    publish(80);
    EXPECT_EQ(slot.Overwrites(), 1u);
}

TEST_F(DisplaySlotTest, ReusesOnePoolBlockAcrossOneHundredClears)
{
    const auto pool = FrameMemoryPool::Create(m_layout.totalBytes, 1);
    ASSERT_TRUE(pool);
    DisplaySlot slot;
    EXPECT_FALSE(slot.LoadLatest());
    slot.Clear();
    EXPECT_FALSE(slot.LoadLatest());

    for (std::size_t id = 1; id <= 100; ++id)
    {
        SCOPED_TRACE(id);
        auto packet = this->BindPacket(pool->AcquireBlock(), id);
        ASSERT_TRUE(packet.has_value());
        slot.Publish(std::move(*packet));
        EXPECT_FALSE(pool->AcquireBlock());
        slot.Clear();
        EXPECT_FALSE(slot.LoadLatest());
    }
    EXPECT_TRUE(pool->AcquireBlock());
}

TEST_F(DisplaySlotTest, KeepsSnapshotsAliveAcrossReplacementClearAndPoolDestruction)
{
    auto pool = FrameMemoryPool::Create(m_layout.totalBytes, 2);
    ASSERT_TRUE(pool);
    DisplaySlot slot;

    auto firstPacket = this->BindPacket(pool->AcquireBlock(), 1);
    ASSERT_TRUE(firstPacket.has_value());
    slot.Publish(std::move(*firstPacket));
    auto firstSnapshot = slot.LoadLatest();
    ASSERT_TRUE(firstSnapshot);
    EXPECT_EQ(slot.LoadLatest().get(), firstSnapshot.get());

    auto secondPacket = this->BindPacket(pool->AcquireBlock(), 2);
    ASSERT_TRUE(secondPacket.has_value());
    slot.Publish(std::move(*secondPacket));
    auto secondSnapshot = slot.LoadLatest();
    ASSERT_TRUE(secondSnapshot);
    EXPECT_EQ(secondSnapshot->videoFrame.FrameId(), 2u);
    slot.Clear();
    EXPECT_FALSE(slot.LoadLatest());
    EXPECT_FALSE(pool->AcquireBlock());

    const auto firstPlane = firstSnapshot->videoFrame.GetPlaneView(0);
    ASSERT_TRUE(firstPlane.has_value());
    EXPECT_EQ(firstPlane->data[0], 1);
    firstSnapshot.reset();
    auto recycled = pool->AcquireBlock();
    ASSERT_TRUE(recycled);
    EXPECT_EQ(recycled.get(), firstPlane->data);

    const std::weak_ptr<FrameMemoryPool> poolObserver = pool;
    pool.reset();
    EXPECT_TRUE(poolObserver.expired());
    const auto secondPlane = secondSnapshot->videoFrame.GetPlaneView(0);
    ASSERT_TRUE(secondPlane.has_value());
    EXPECT_EQ(secondPlane->data[0], 2);
}

TEST_F(DisplaySlotTest, PublishReleasesReplacedPacketOutsideTheMutex)
{
    const auto pool = FrameMemoryPool::Create(m_layout.totalBytes, 1);
    ASSERT_TRUE(pool);
    auto replacement = this->BindPacket(pool->AcquireBlock(), 2);
    ASSERT_TRUE(replacement.has_value());
    this->ExpectReleaseOutsideLock(std::move(replacement));
}

TEST_F(DisplaySlotTest, ClearReleasesCurrentPacketOutsideTheMutex)
{
    this->ExpectReleaseOutsideLock(std::nullopt);
}

TEST_F(DisplaySlotTest, ConcurrentReadsObserveCompletePacketsInPublishOrder)
{
    using namespace std::chrono_literals;

    constexpr std::size_t frameCount = 200'000;
    const auto pool = FrameMemoryPool::Create(m_layout.totalBytes, 3);
    ASSERT_TRUE(pool);
    DisplaySlot slot;
    std::promise<void> firstSnapshotRead;
    auto firstReadSignal = firstSnapshotRead.get_future();
    std::atomic<bool> producerDone{false};
    std::size_t published = 0;

    std::thread producer([&]
    {
        for (std::size_t id = 1; id <= frameCount; ++id)
        {
            auto packet = this->BindPacket(pool->AcquireBlock(), id);
            if (!packet)
            {
                break;
            }
            slot.Publish(std::move(*packet));
            ++published;
            if (id == 1 && firstReadSignal.wait_for(5s) != std::future_status::ready)
            {
                break;
            }
        }
        producerDone.store(true, std::memory_order_release);
    });

    std::size_t lastSeen = 0;
    while (!producerDone.load(std::memory_order_acquire))
    {
        const auto snapshot = slot.LoadLatest();
        if (!snapshot)
        {
            std::this_thread::yield();
            continue;
        }
        if (lastSeen == 0)
        {
            firstSnapshotRead.set_value();
        }
        const auto id = snapshot->videoFrame.FrameId();
        const auto plane = snapshot->videoFrame.GetPlaneView(0);
        if (id == 0 || id < lastSeen || id > frameCount || !plane ||
            snapshot->videoFrame.TimeStamp() != static_cast<std::int64_t>(id) || plane->data[0] != static_cast<std::uint8_t>(id))
        {
            ADD_FAILURE() << "Invalid snapshot: previous id " << lastSeen << ", observed id " << id;
            break;
        }
        lastSeen = id;
    }
    producer.join();

    EXPECT_GT(lastSeen, 0u);
    EXPECT_EQ(published, frameCount);
    const auto latest = slot.LoadLatest();
    ASSERT_TRUE(latest);
    EXPECT_EQ(latest->videoFrame.FrameId(), frameCount);
}
}  // namespace
