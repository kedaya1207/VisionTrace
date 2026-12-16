#pragma once
#include "vtrace/core/IFrameSource.hpp"
#include "vtrace/core/PixelFormat.hpp"
#include "vtrace/core/FrameMemoryPool.hpp"
#include "vtrace/core/ChannelStats.hpp"
#include "vtrace/core/FramePacer.hpp"
#include <optional>
#include <thread>
#include <memory>
#include <atomic>

namespace vtrace::core
{
class VirtualCameraSource : public IFrameSource
{
public:
    struct VirtualCameraConfig
    {
        size_t width = 0;
        size_t height = 0;
        PixelFormat format = PixelFormat::Gray8;
        int fps = 60;
    };
    
public:
    VirtualCameraSource(const VirtualCameraConfig& config, std::shared_ptr<FrameMemoryPool> framePool);
    ~VirtualCameraSource();

    virtual bool Start(FrameCallback onFrame, ChannelStats& stats) override;
    virtual void Stop() noexcept override;

private:
    void FrameAcquisition(ChannelStats& stats) noexcept;
    void FillPixels(std::uint8_t* blockPtr);

private:
    VirtualCameraConfig m_config;
    FrameLayout m_frameLayout;
    std::shared_ptr<FrameMemoryPool> m_memoryPool;
    std::optional<FramePacer> m_pacer;
    std::thread m_sourceThread;
    FrameCallback m_onFrame;
    std::atomic_bool m_stopRequested = false;
    uint64_t m_frameId = 0;
};
} // namespace vtrace::core