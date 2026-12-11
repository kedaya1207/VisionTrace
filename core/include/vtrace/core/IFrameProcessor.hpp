#pragma once
#include "vtrace/core/RenderPacket.hpp"

namespace vtrace::core
{
class IFrameProcessor
{
public:
    virtual ~IFrameProcessor() = default;

    virtual RenderPacket Process(VideoFrame&& videoFrame) = 0;
};
} // namespace vtrace::core
