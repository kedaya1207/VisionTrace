#include "vtrace/app/ChannelSession.hpp"
#include "vtrace/core/FrameMemoryPool.hpp"
#include "vtrace/core/VirtualCameraSource.hpp"
#include "vtrace/core/PassThroughProcessor.hpp"

vtrace::app::ChannelSession::ChannelSession(const ChannelConfig& config, render::IVideoRenderer* render) 
    : m_config(config)
    , m_render(render)
{
    if (m_render == nullptr)
    {
        throw std::invalid_argument("Renderer cannot be null");
    }
    this->InitPipeline();
}

bool vtrace::app::ChannelSession::Start() 
{
    return m_pipeline->Start();
}

void vtrace::app::ChannelSession::Stop() 
{
    m_pipeline->Stop();
    m_render->Clear();
    m_lastFrameId = 0;
}

void vtrace::app::ChannelSession::RefreshFrame() 
{
    auto renderPacket = m_pipeline->LoadLatest();
    if (renderPacket == nullptr)
    {
        return;
    }
    size_t frameId = renderPacket->videoFrame.FrameId();
    if (frameId == m_lastFrameId)
    {
        return;
    }
    m_render->RenderPacket(*renderPacket);
    m_lastFrameId = frameId;
}

vtrace::core::ChannelStatsSnapshot vtrace::app::ChannelSession::GetStatsSnapshot() const
{
    auto stats = m_pipeline->GetStatsSnapshot();
    if (auto pool = m_pool.lock())
    {
        stats.poolAvailable = pool->AvailableBlocks();
        stats.poolCapacity = static_cast<std::size_t>(m_config.poolBlockCount);
    }
    return stats;
}

void vtrace::app::ChannelSession::InitPipeline() 
{
    auto frameLayout = core::FrameLayout::CalculateFrameLayout(m_config.width, m_config.height, m_config.format);
    if (frameLayout == std::nullopt)
    {
        throw std::runtime_error("Failed to InitPipeline");
    }
    auto memoryPool = core::FrameMemoryPool::Create(frameLayout->totalBytes, m_config.poolBlockCount);
    m_pool = memoryPool;
    const core::VirtualCameraSource::VirtualCameraConfig config{m_config.width, m_config.height, m_config.format, m_config.fps};
    auto source = std::make_unique<core::VirtualCameraSource>(config, memoryPool);
    auto processor = std::make_unique<core::PassThroughProcessor>();
    m_pipeline = std::make_unique<core::ChannelPipeline>(std::move(source), std::move(processor), m_config.queueCapacity);
}

QWidget* vtrace::app::ChannelSession::AsWidget()
{
    return m_render->AsWidget();
}
