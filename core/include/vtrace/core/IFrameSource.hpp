#pragma once
#include <functional>
#include "vtrace/core/VideoFrame.hpp"

namespace vtrace::core
{
class ChannelStats;
class IFrameSource
{
public:
    virtual ~IFrameSource() = default;

    using FrameCallback = std::function<void(VideoFrame&&)>;

    virtual bool Start(FrameCallback onFrame, ChannelStats& stats) = 0;
    virtual void Stop() noexcept = 0;
};
} // namespace vtrace::core
