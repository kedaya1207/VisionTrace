#include "vtrace/core/PixelFormat.hpp"
#include "vtrace/core/MemoryUtil.hpp"

#include <cstddef>
#include <limits>

namespace vtrace::core
{
constexpr auto g_maxSize = (std::numeric_limits<std::size_t>::max)();

bool AppendPlane(FrameLayout& frameLayout, std::size_t rowBytes, std::size_t rowCount, std::size_t alignment)
{
    auto strideBytes = rowBytes;
    if (!MemoryUtil::AlignUp(strideBytes, alignment))
    {
        return false;
    }

    // 在相乘前，同时检查平面尺寸和累积尺寸
    const auto remainingBytes = g_maxSize - frameLayout.totalBytes;
    if (strideBytes > remainingBytes / rowCount)
    {
        return false;
    }

    frameLayout.planes.push_back({frameLayout.totalBytes, strideBytes, rowCount});
    frameLayout.totalBytes += strideBytes * rowCount;
    return true;
}


std::optional<FrameLayout> FrameLayout::CalculateFrameLayout(std::size_t width, std::size_t height, PixelFormat format, std::size_t alignment)
{
    if (width == 0 || height == 0)
    {
        return std::nullopt;
    }

    FrameLayout frameLayout{};
    frameLayout.format = format;
    frameLayout.width = width;
    frameLayout.height = height;

    if (format == PixelFormat::Gray8)
    {
        if (!AppendPlane(frameLayout, width, height, alignment))
        {
            return std::nullopt;
        }
    }
    else if (format == PixelFormat::RGB24 || format == PixelFormat::BGR24)
    {
        if (width > g_maxSize / 3 || !AppendPlane(frameLayout, width * 3, height, alignment))
        {
            return std::nullopt;
        }
    }
    else if (format == PixelFormat::YUV420P)
    {
        const auto chromaWidth = width / 2 + width % 2;
        const auto chromaHeight = height / 2 + height % 2;
        if (!AppendPlane(frameLayout, width, height, alignment) ||
            !AppendPlane(frameLayout, chromaWidth, chromaHeight, alignment) ||
            !AppendPlane(frameLayout, chromaWidth, chromaHeight, alignment))
        {
            return std::nullopt;
        }
    }
    else if (format == PixelFormat::NV12)
    {
        const auto chromaWidth = width / 2 + width % 2;
        const auto chromaHeight = height / 2 + height % 2;
        if (chromaWidth > g_maxSize / 2 ||
            !AppendPlane(frameLayout, width, height, alignment) ||
            !AppendPlane(frameLayout, chromaWidth * 2, chromaHeight, alignment))
        {
            return std::nullopt;
        }
    }
    else
    {
        return std::nullopt;
    }

    frameLayout.planeCount = static_cast<int>(frameLayout.planes.size());
    return frameLayout;
}
}// namespace core