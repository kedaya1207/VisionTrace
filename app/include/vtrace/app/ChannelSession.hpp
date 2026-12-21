#pragma once
#include <memory>
#include "vtrace/core/FrameMemoryPool.hpp"
#include <QWidget>
#include "vtrace/core/ChannelPipeline.hpp"
#include "vtrace/render/IVideoRenderer.hpp"
#include "vtrace/core/ChannelStats.hpp"

namespace vtrace::app
{
struct ChannelConfig
{
    size_t width = 640;
    size_t height = 480;
    core::PixelFormat format = core::PixelFormat::NV12;
    int fps = 60;
    size_t queueCapacity = 4;
    int poolBlockCount = 8;
    //int alignment = 64;
};

class ChannelSession
{
public:
    ChannelSession(const ChannelConfig& config, render::IVideoRenderer* render);
    ~ChannelSession() = default;

    [[nodiscard]] bool Start();
    void Stop();
    void RefreshFrame();
    core::ChannelStatsSnapshot GetStatsSnapshot() const;
    QWidget* AsWidget();

private:
    void InitPipeline();
    

private:
    ChannelConfig m_config;
    std::weak_ptr<core::FrameMemoryPool> m_pool;
    std::unique_ptr<core::ChannelPipeline> m_pipeline;
    render::IVideoRenderer* m_render;
    size_t m_lastFrameId = 0;
};
} // namespace vtrace::app
