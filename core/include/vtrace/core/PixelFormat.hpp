#pragma once
#include <vector>
#include <optional>

namespace vtrace::core
{
class Plane
{
public:
    size_t offsetBytes;
    size_t strideBytes;
    size_t rowCount;
};

enum class PixelFormat
{
    Unknown,
    Gray8,
    RGB24,
    BGR24,
    NV12,
    YUV420P
};

class FrameLayout
{
public:
    static std::optional<FrameLayout> CalculateFrameLayout(size_t width, size_t height, PixelFormat format, size_t alignment = 64);

public:
    size_t width;
    size_t height;
    PixelFormat format = PixelFormat::Unknown;
    int planeCount;
    std::vector<Plane> planes;
    size_t totalBytes;
};
}// namespacce core