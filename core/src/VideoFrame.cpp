#include "vtrace/core/VideoFrame.hpp"
#include <chrono>

namespace vtrace::core
{
std::optional<VideoFrame> VideoFrame::BindBuffer(std::shared_ptr<uint8_t> buffer, size_t capacity, const FrameLayout& layout, size_t frameId, int64_t timestamp)
{
    if (layout.totalBytes > capacity || buffer == nullptr)
    {
        return std::nullopt;
    }
    if (layout.planes.size() != layout.planeCount || layout.planes.empty())
    {
        return std::nullopt;
    }
    for (const auto& plane : layout.planes)
    {
        if (plane.offsetBytes >= layout.totalBytes ||
            plane.strideBytes == 0 ||
            plane.rowCount == 0 ||
            plane.rowCount > (layout.totalBytes - plane.offsetBytes) / plane.strideBytes)
        {
            return std::nullopt;
        }
    }
    
    VideoFrame videoFrame;
    videoFrame.m_buffer = std::move(buffer);
    videoFrame.m_bufferCapacity = capacity;
    videoFrame.m_frameLayout = layout;
    videoFrame.m_frameId = frameId;
    videoFrame.m_timeStampNs = timestamp;
    return videoFrame;
}

bool VideoFrame::IsValid() const
{
    return m_buffer == nullptr ? false : true;
}

int VideoFrame::PlaneCount() const
{
    return m_frameLayout.planeCount;
}

std::optional<VideoFrame::PlaneView> VideoFrame::GetPlaneView(int index) const
{
    if (m_buffer == nullptr || index < 0 || index >= m_frameLayout.planeCount)
    {
        return std::nullopt;
    }
    const Plane& plane = m_frameLayout.planes[index];
    VideoFrame::PlaneView view;
    view.rowCount = plane.rowCount;
    view.strideBytes  = plane.strideBytes;
    view.data = m_buffer.get() + plane.offsetBytes;
    return view;
}

size_t VideoFrame::FrameId() const
{
    return m_frameId;
}

int64_t VideoFrame::TimeStamp() const
{
    return m_timeStampNs;
}

size_t VideoFrame::Width() const
{
    return m_frameLayout.width;
}

size_t VideoFrame::Height() const
{
    return m_frameLayout.height;
}

PixelFormat VideoFrame::Format() const noexcept
{
    return m_frameLayout.format;
}
}// namespace core