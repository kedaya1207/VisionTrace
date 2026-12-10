#include <cstddef>
#include <initializer_list>
#include <limits>

#include <gtest/gtest.h>

#include "vtrace/core/PixelFormat.hpp"

namespace
{
using vtrace::core::FrameLayout;
using vtrace::core::PixelFormat;
using vtrace::core::Plane;

constexpr auto g_maxSize = (std::numeric_limits<std::size_t>::max)();

void ExpectLayout(PixelFormat format, std::size_t width, std::size_t height, std::initializer_list<Plane> expectedPlaneList, std::size_t expectedTotalBytes)
{
    SCOPED_TRACE(::testing::Message() << width << 'x' << height);
    const auto layout = FrameLayout::CalculateFrameLayout(width, height, format);
    ASSERT_TRUE(layout.has_value());
    EXPECT_EQ(layout->width, width);
    EXPECT_EQ(layout->height, height);
    EXPECT_EQ(layout->format, format);
    EXPECT_EQ(layout->planeCount, static_cast<int>(expectedPlaneList.size()));
    ASSERT_EQ(layout->planes.size(), expectedPlaneList.size());
    EXPECT_EQ(layout->totalBytes, expectedTotalBytes);

    std::size_t planeIndex = 0;
    for (const auto& expected : expectedPlaneList)
    {
        SCOPED_TRACE(planeIndex);
        const auto& actual = layout->planes[planeIndex];
        EXPECT_EQ(actual.offsetBytes, expected.offsetBytes);
        EXPECT_EQ(actual.strideBytes, expected.strideBytes);
        EXPECT_EQ(actual.rowCount, expected.rowCount);
        ++planeIndex;
    }
}

TEST(FrameLayoutTest, IncludesPaddingInGray8AndPackedColor)
{
    ExpectLayout(PixelFormat::Gray8, 65, 2, {{0, 128, 2}}, 256);
    ExpectLayout(PixelFormat::RGB24, 22, 2, {{0, 128, 2}}, 256);
    ExpectLayout(PixelFormat::BGR24, 22, 2, {{0, 128, 2}}, 256);
}

TEST(FrameLayoutTest, CalculatesNv12ForEvenAndOddDimensions)
{
    ExpectLayout(PixelFormat::NV12, 1918, 1080, {{0, 1920, 1080}, {2073600, 1920, 540}}, 3110400);
    ExpectLayout(PixelFormat::NV12, 1919, 1081, {{0, 1920, 1081}, {2075520, 1920, 541}}, 3114240);
}

TEST(FrameLayoutTest, CalculatesYuv420pForEvenAndOddDimensions)
{
    ExpectLayout(PixelFormat::YUV420P, 1918, 1080, {{0, 1920, 1080}, {2073600, 960, 540}, {2592000, 960, 540}}, 3110400);
    ExpectLayout(PixelFormat::YUV420P, 1919, 1081, {{0, 1920, 1081}, {2075520, 960, 541}, {2594880, 960, 541}}, 3114240);
}

TEST(FrameLayoutTest, RejectsInvalidArguments)
{
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(0, 2, PixelFormat::Gray8));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(3, 0, PixelFormat::Gray8));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8, 0));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Gray8, 3));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(3, 2, PixelFormat::Unknown));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(3, 2, static_cast<PixelFormat>(99)));
}

TEST(FrameLayoutTest, RejectsRowByteOverflow)
{
    const auto packedWidth = g_maxSize / 3 + 1;
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(packedWidth, 1, PixelFormat::RGB24));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(packedWidth, 1, PixelFormat::BGR24));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(g_maxSize, 1, PixelFormat::NV12, 1));
}

TEST(FrameLayoutTest, RejectsStrideAndPlaneSizeOverflow)
{
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(g_maxSize, 1, PixelFormat::Gray8));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(64, g_maxSize / 64 + 1, PixelFormat::Gray8));
}

TEST(FrameLayoutTest, RejectsOverflowWhenAddingChromaPlanes)
{
    const auto height = g_maxSize / 2 + 1;
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(1, height, PixelFormat::NV12, 1));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(1, height, PixelFormat::YUV420P, 1));
    EXPECT_FALSE(FrameLayout::CalculateFrameLayout(1, g_maxSize, PixelFormat::YUV420P, 1));
}

TEST(FrameLayoutTest, AcceptsLargestRepresentableLayouts)
{
    constexpr auto largestAlignedStride = g_maxSize - 63;
    ExpectLayout(PixelFormat::Gray8, largestAlignedStride, 1, {{0, largestAlignedStride, 1}}, largestAlignedStride);

    const auto nv12 = FrameLayout::CalculateFrameLayout(1, g_maxSize / 2, PixelFormat::NV12, 1);
    ASSERT_TRUE(nv12.has_value());
    EXPECT_EQ(nv12->totalBytes, g_maxSize);
}

}  // namespace
