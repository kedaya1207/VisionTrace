#pragma  once
#include "vtrace/core/VideoFrame.hpp"
#include <vector>

namespace vtrace::core
{
class DetectResult
{

};

struct RenderPacket
{
    VideoFrame videoFrame;
    std::vector<DetectResult> detectResultVec;
};
}// namespace core