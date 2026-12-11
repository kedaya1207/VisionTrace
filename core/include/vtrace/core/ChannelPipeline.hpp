#pragma once
#include <memory>
#include <thread>
#include <mutex>
#include <condition_variable>
#include "vtrace/core/FrameMemoryPool.hpp"
#include "vtrace/core/IFrameSource.hpp"
#include "vtrace/core/IFrameProcessor.hpp"
#include "vtrace/core/SpscRingBuffer.hpp"
#include "vtrace/core/DisplaySlot.hpp"
#include "vtrace/core/ChannelStats.hpp"

namespace vtrace::core
{
class ChannelPipeline
{
public:
    ChannelPipeline(std::unique_ptr<IFrameSource> source, std::unique_ptr<IFrameProcessor> processor, size_t queueCapacity);
    ~ChannelPipeline();

    bool Start();
    bool Stop();
    std::shared_ptr<const vtrace::core::RenderPacket> LoadLatest();
    vtrace::core::ChannelStatsSnapshot GetStatsSnapshot() const;

private:
    void OnFrame(VideoFrame&& videoFrame);
    void ProcessLoop();

private:
    std::shared_ptr<FrameMemoryPool> m_framePool;
    SpscRingBuffer<VideoFrame> m_ringBuffer;
    DisplaySlot m_displaySlot;
    ChannelStats m_channelStats;
    std::unique_ptr<IFrameSource> m_frameSource;
    std::unique_ptr<IFrameProcessor> m_frameProcessor;
    //std::thread m_cptureThread;
    std::thread m_processThread;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_hasWork = false;
    bool m_stopRequested = false;
};
} // namespace vtrace::core
