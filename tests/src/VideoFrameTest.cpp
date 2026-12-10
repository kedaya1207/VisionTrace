#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>

#include <gtest/gtest.h>

#include "vtrace/core/VideoFrame.hpp"

namespace
{
using vtrace::core::FrameLayout;
using vtrace::core::PixelFormat;
using vtrace::core::VideoFrame;

std::shared_ptr<std::uint8_t> MakeBuffer(std::size_t capacity)
{
    return std::shared_ptr<std::uint8_t>(new std::uint8_t[capacity]{}, std::default_delete<std::uint8_t[]>{});
}

void ExpectPlaneView(const VideoFrame& frame, int index, const std::uint8_t* data, std::size_t strideBytes, std::size_t rowCount)
{
    SCOPED_TRACE(index);
    const auto view = frame.GetPlaneView(index);
    ASSERT_TRUE(view.has_value());
    EXPECT_EQ(view->data, data);
    EXPECT_EQ(view->strideBytes, strideBytes);
    EXPECT_EQ(view->rowCount, rowCount);
}

TEST(VideoFrameTest, BindsExactCapacityAndPreservesMetadata)
{
    const auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
    ASSERT_TRUE(layout.has_value());
    const auto buffer = MakeBuffer(layout->totalBytes);
    const auto frame = VideoFrame::BindBuffer(buffer, layout->totalBytes, *layout, 7, 1000);
    ASSERT_TRUE(frame.has_value());

    EXPECT_TRUE(frame->IsValid());
    EXPECT_EQ(frame->Width(), 3u);
    EXPECT_EQ(frame->Height(), 2u);
    EXPECT_EQ(frame->Format(), PixelFormat::Gray8);
    EXPECT_EQ(frame->FrameId(), 7u);
    EXPECT_EQ(frame->TimeStamp(), 1000);
    EXPECT_EQ(frame->PlaneCount(), 1);
    ExpectPlaneView(*frame, 0, buffer.get(), 64, 2);
}

TEST(VideoFrameTest, ReadsSmallNv12AndYuv420pPlanes)
{
    const auto nv12 = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::NV12);
    ASSERT_TRUE(nv12.has_value());
    ASSERT_EQ(nv12->totalBytes, 192u);
    const auto nv12Buffer = MakeBuffer(nv12->totalBytes);
    const auto nv12Frame = VideoFrame::BindBuffer(nv12Buffer, nv12->totalBytes, *nv12, 0, 0);
    ASSERT_TRUE(nv12Frame.has_value());
    EXPECT_EQ(nv12Frame->Format(), PixelFormat::NV12);
    EXPECT_EQ(nv12Frame->PlaneCount(), 2);
    ExpectPlaneView(*nv12Frame, 0, nv12Buffer.get(), 64, 2);
    ExpectPlaneView(*nv12Frame, 1, nv12Buffer.get() + 128, 64, 1);

    const auto yuv420p = FrameLayout::CalculateFrameLayout(65, 3, PixelFormat::YUV420P);
    ASSERT_TRUE(yuv420p.has_value());
    ASSERT_EQ(yuv420p->totalBytes, 640u);
    const auto yuv420pBuffer = MakeBuffer(yuv420p->totalBytes);
    const auto yuv420pFrame = VideoFrame::BindBuffer(yuv420pBuffer, yuv420p->totalBytes, *yuv420p, 0, 0);
    ASSERT_TRUE(yuv420pFrame.has_value());
    EXPECT_EQ(yuv420pFrame->Format(), PixelFormat::YUV420P);
    EXPECT_EQ(yuv420pFrame->PlaneCount(), 3);
    ExpectPlaneView(*yuv420pFrame, 0, yuv420pBuffer.get(), 128, 3);
    ExpectPlaneView(*yuv420pFrame, 1, yuv420pBuffer.get() + 384, 64, 2);
    ExpectPlaneView(*yuv420pFrame, 2, yuv420pBuffer.get() + 512, 64, 2);
}

TEST(VideoFrameTest, RejectsNullAndUndersizedBuffers)
{
    const auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
    ASSERT_TRUE(layout.has_value());

    EXPECT_FALSE(VideoFrame::BindBuffer(nullptr, layout->totalBytes, *layout, 0, 0));
    const auto capacity = layout->totalBytes - 1;
    EXPECT_FALSE(VideoFrame::BindBuffer(MakeBuffer(capacity), capacity, *layout, 0, 0));
}

TEST(VideoFrameTest, RejectsEmptyAndMismatchedLayouts)
{
    auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
    ASSERT_TRUE(layout.has_value());
    const auto buffer = MakeBuffer(layout->totalBytes);

    EXPECT_FALSE(VideoFrame::BindBuffer(buffer, layout->totalBytes, FrameLayout{}, 0, 0));
    ++layout->planeCount;
    EXPECT_FALSE(VideoFrame::BindBuffer(buffer, layout->totalBytes, *layout, 0, 0));
}

TEST(VideoFrameTest, RejectsPlaneBeyondFrameEvenWithExtraCapacity)
{
    auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
    ASSERT_TRUE(layout.has_value());
    constexpr std::size_t capacity = 256;
    const auto buffer = MakeBuffer(capacity);

    layout->planes[0].offsetBytes = 64;
    EXPECT_FALSE(VideoFrame::BindBuffer(buffer, capacity, *layout, 0, 0));

    layout->planes[0].offsetBytes = layout->totalBytes;
    EXPECT_FALSE(VideoFrame::BindBuffer(buffer, capacity, *layout, 0, 0));

    layout->planes[0].offsetBytes = (std::numeric_limits<std::size_t>::max)();
    EXPECT_FALSE(VideoFrame::BindBuffer(buffer, capacity, *layout, 0, 0));
}

TEST(VideoFrameTest, RejectsZeroStrideAndZeroRows)
{
    const auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
    ASSERT_TRUE(layout.has_value());
    const auto buffer = MakeBuffer(layout->totalBytes);

    auto invalidLayout = *layout;
    invalidLayout.planes[0].strideBytes = 0;
    EXPECT_FALSE(VideoFrame::BindBuffer(buffer, layout->totalBytes, invalidLayout, 0, 0));

    invalidLayout = *layout;
    invalidLayout.planes[0].rowCount = 0;
    EXPECT_FALSE(VideoFrame::BindBuffer(buffer, layout->totalBytes, invalidLayout, 0, 0));
}

TEST(VideoFrameTest, RejectsInvalidIndicesAndMovedFromViews)
{
    const auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
    ASSERT_TRUE(layout.has_value());
    const auto buffer = MakeBuffer(layout->totalBytes);
    auto frame = VideoFrame::BindBuffer(buffer, layout->totalBytes, *layout, 0, 0);
    ASSERT_TRUE(frame.has_value());

    EXPECT_FALSE(frame->GetPlaneView(-1));
    EXPECT_FALSE(frame->GetPlaneView(frame->PlaneCount()));

    const auto movedFrame = std::move(*frame);
    EXPECT_FALSE(frame->IsValid());
    EXPECT_FALSE(frame->GetPlaneView(0));
    EXPECT_TRUE(movedFrame.IsValid());
    ExpectPlaneView(movedFrame, 0, buffer.get(), 64, 2);
}

TEST(VideoFrameTest, CopyKeepsPixelsAliveUntilLastFrameIsReleased)
{
    const auto layout = FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8);
    ASSERT_TRUE(layout.has_value());
    ASSERT_EQ(layout->totalBytes, 128u);
    auto buffer = MakeBuffer(layout->totalBytes);
    const auto* originalData = buffer.get();
    buffer.get()[64] = 42;
    const std::weak_ptr<std::uint8_t> observer = buffer;

    auto frame = VideoFrame::BindBuffer(buffer, layout->totalBytes, *layout, 0, 0);
    ASSERT_TRUE(frame.has_value());
    auto copy = frame;
    frame.reset();
    buffer.reset();

    ASSERT_FALSE(observer.expired());
    const auto view = copy->GetPlaneView(0);
    ASSERT_TRUE(view.has_value());
    ASSERT_EQ(view->data, originalData);
    ASSERT_EQ(view->strideBytes, 64u);
    EXPECT_EQ(view->data[view->strideBytes], 42);

    copy.reset();
    EXPECT_TRUE(observer.expired());
}
}  // namespace
