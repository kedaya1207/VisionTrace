#pragma once
#include <memory>
#include "vtrace/core/PixelFormat.hpp"

namespace vtrace::core
{
class VideoFrame
{
public:
    struct PlaneView
    {
        const std::uint8_t* data;
        std::size_t strideBytes;
        std::size_t rowCount;
    };

public:
    static std::optional<VideoFrame> BindBuffer(std::shared_ptr<uint8_t> buffer, size_t capacity, const FrameLayout& layout, size_t frameId, int64_t timestamp);
    bool IsValid() const;
    int PlaneCount() const;
    std::optional<VideoFrame::PlaneView> GetPlaneView(int index) const;
    size_t FrameId() const;
    int64_t TimeStamp() const;
    size_t Width() const;
    size_t Height() const;
    PixelFormat Format() const noexcept;

private:
    VideoFrame() = default;

private:
    std::shared_ptr<uint8_t> m_buffer = nullptr;
    size_t m_bufferCapacity;
    size_t m_frameId;
    int64_t m_timeStampNs;
    FrameLayout m_frameLayout;
};
}// namespace core