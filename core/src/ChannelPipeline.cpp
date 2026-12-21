#include "vtrace/core/ChannelPipeline.hpp"
#include "vtrace/core/PassThroughProcessor.hpp"
#include "vtrace/core/Clock.hpp"
#include <stdexcept>
#include <tracy/Tracy.hpp>

vtrace::core::ChannelPipeline::ChannelPipeline(std::unique_ptr<IFrameSource> source, std::unique_ptr<IFrameProcessor> processor, size_t queueCapacity) 
    : m_ringBuffer(SpscRingBuffer<VideoFrame>(queueCapacity))
    , m_frameSource(std::move(source))
    , m_frameProcessor(std::move(processor))
{
    if (!m_frameSource || !m_frameProcessor)
    {
        throw std::invalid_argument("ChannelPipeline requires a source and a processor");
    }
}

vtrace::core::ChannelPipeline::~ChannelPipeline() 
{
    this->Stop();
}

bool vtrace::core::ChannelPipeline::Start()
{
    if (m_processThread.joinable())
    {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_hasWork = false;
        m_stopRequested = false;
    }
    // 先创建处理线程再启动源
    m_processThread = std::thread(&ChannelPipeline::ProcessLoop, this);
    try
    {
        if (m_frameSource->Start(std::bind(&ChannelPipeline::OnFrame, this, std::placeholders::_1), std::ref(m_channelStats)))
        {
            return true;
        }
    }
    catch(...)
    {
        this->Stop();
        throw;
    }
    this->Stop();
    return false;
}

bool vtrace::core::ChannelPipeline::Stop()
{
    if (m_processThread.joinable() == false)
    {
        return true;
    }
    m_frameSource->Stop();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stopRequested = true;
    }
    m_cv.notify_one();
    m_processThread.join();
    m_ringBuffer.Clear();
    m_displaySlot.Clear();
    return true;
}

std::shared_ptr<const vtrace::core::RenderPacket> vtrace::core::ChannelPipeline::LoadLatest()
{
    return m_displaySlot.LoadLatest();
}

vtrace::core::ChannelStatsSnapshot vtrace::core::ChannelPipeline::GetStatsSnapshot() const
{
    auto stats = m_channelStats.GetSnapshot();
    stats.previewOverwrites = m_displaySlot.Overwrites();
    return stats;
}

void vtrace::core::ChannelPipeline::OnFrame(VideoFrame&& videoFrame) 
{
    bool res = m_ringBuffer.TryPush(std::move(videoFrame));
    if (res == false)// 环形队列满了之后直接把这一帧丢掉了
    {
        m_channelStats.RecordQueueDrop();
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_hasWork = true;
    }
    m_cv.notify_one();
}

void vtrace::core::ChannelPipeline::ProcessLoop() 
{
    while (true)
    {
        bool stopping = false;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_cv.wait(lock, [this]{
                return m_hasWork || m_stopRequested;
            });
            m_hasWork = false;
            stopping = m_stopRequested;
        }
        while (auto videoFrame = m_ringBuffer.TryPop())
        {
            ZoneScopedN("Pipeline.ProcessAndPublish");
            const auto startNs = Clock::NowNs();
            auto renderPacket = m_frameProcessor->Process(std::move(*videoFrame));
            const auto elapsedNs = Clock::NowNs() - startNs;

            m_channelStats.SetLastProcessingUs(static_cast<std::uint64_t>(elapsedNs / 1'000));
            m_displaySlot.Publish(std::move(renderPacket));
        }
        if (stopping)
        {
            return;
        }
    }
}
