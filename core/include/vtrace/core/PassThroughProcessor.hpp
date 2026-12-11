#pragma once
#include "vtrace/core/IFrameProcessor.hpp"

namespace vtrace::core
{
class PassThroughProcessor : public IFrameProcessor
{
public:
    virtual RenderPacket Process(VideoFrame&& videoFrame) override;
};
} // namespace vtrace::core
