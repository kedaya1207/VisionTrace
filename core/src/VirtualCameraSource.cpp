#include "vtrace/core/VirtualCameraSource.hpp"
#include "vtrace/core/Clock.hpp"
#include <cstdio>
#include <tracy/Tracy.hpp>
#include <exception>
#include <spdlog/spdlog.h>

namespace
{
void ReportAcquisitionError(const char* message) noexcept
{
    try
    {
        if (auto logger = spdlog::default_logger())
        {
            logger->error("VirtualCameraSource acquisition failed: {}", message);
            return;
        }
    }
    catch (...)
    {
        // 日志失败时回退到标准错误，避免异常逃出采集线程。
    }
    std::fprintf(stderr, "VirtualCameraSource acquisition failed: %s\n", message);
}
}

vtrace::core::VirtualCameraSource::VirtualCameraSource(const VirtualCameraConfig& config, std::shared_ptr<FrameMemoryPool> framePool) 
    : m_config(config)
    , m_memoryPool(std::move(framePool))
{
    if (config.fps <= 0)
    {
        throw std::invalid_argument("Invalid Fps");
    }
    auto frameLayout = FrameLayout::CalculateFrameLayout(config.width, config.height, config.format);
    if (frameLayout == std::nullopt)
    {
        throw std::invalid_argument("FrameLayout Error");
    }
    m_frameLayout = std::move(frameLayout.value());
    if (!m_memoryPool || m_memoryPool->BlockSize() < m_frameLayout.totalBytes)
    {
        throw std::invalid_argument("Invalid frame memory pool");
    }
    if (config.format != PixelFormat::Gray8 && config.format != PixelFormat::NV12)
    {
        throw std::invalid_argument("Invalid PixelFormat");
    }
}

vtrace::core::VirtualCameraSource::~VirtualCameraSource() 
{
    this->Stop();
}

bool vtrace::core::VirtualCameraSource::Start(FrameCallback onFrame, ChannelStats& stats)
{
    if (!onFrame ||m_sourceThread.joinable())
    {
        return false;
    }
    m_pacer.emplace(m_config.fps);
    m_stopRequested.store(false, std::memory_order_relaxed);
    m_onFrame = std::move(onFrame);
    try
    {
        m_sourceThread = std::thread(&vtrace::core::VirtualCameraSource::FrameAcquisition, this, std::ref(stats));
    }
    catch (...)
    {
        m_onFrame = nullptr;
        m_pacer.reset();
        throw;
    }
    return true;
}

void vtrace::core::VirtualCameraSource::Stop() noexcept 
{
    if (m_sourceThread.joinable() == false)
    {
        return;
    }
    m_stopRequested.store(true, std::memory_order_relaxed);
    m_pacer->Interrupt();
    m_sourceThread.join();
    m_pacer.reset();
    m_onFrame = nullptr;
}

void vtrace::core::VirtualCameraSource::FrameAcquisition(ChannelStats& stats) noexcept
try
{
    while (m_stopRequested.load(std::memory_order_relaxed) == false)
    {
        auto result = m_pacer->WaitNext();
        if (result == std::nullopt)
        {
            break;
        }
        m_frameId += 1 + result->skippedPeriods;
        stats.RecordCaptureAttempt(result->skippedPeriods);
        std::shared_ptr<uint8_t> blockPtr = m_memoryPool->AcquireBlock();
        if (blockPtr == nullptr)
        {
            stats.RecordPoolDrop();// 记录池耗尽
            continue;
        }
        {
            ZoneScopedN("Capture.FillPixels");
            this->FillPixels(blockPtr.get());
        }
        auto videoFrame = VideoFrame::BindBuffer(std::move(blockPtr), m_memoryPool->BlockSize(), m_frameLayout, m_frameId, Clock::NowNs());
        if (videoFrame == std::nullopt)
        {
            continue;
        }
        stats.RecordCaptured();
        this->m_onFrame(std::move(*videoFrame));
    }
}
catch (const std::exception& error)
{
    ReportAcquisitionError(error.what());
}
catch (...)
{
    ReportAcquisitionError("unknown exception");
}

void vtrace::core::VirtualCameraSource::FillPixels(std::uint8_t* blockPtr) 
{
    const auto offset = (m_frameId * 4) % 128;// 每帧右移4像素
    if (m_config.format == PixelFormat::Gray8)
    {
        for (size_t y = 0; y < m_config.height; ++y)
        {
            auto row = blockPtr + m_frameLayout.planes[0].offsetBytes + y * m_frameLayout.planes[0].strideBytes;
            for (size_t x = 0; x < m_config.width; ++x)
            {

                const auto position = (x + 128 - offset) % 128;
                row[x] = position < 64 ? 32 : 224;
            }
        }
    }
    else if (m_config.format == PixelFormat::NV12)
    {
        for (size_t y = 0; y < m_config.height; ++y)
        {
            auto row = blockPtr + m_frameLayout.planes[0].offsetBytes + y * m_frameLayout.planes[0].strideBytes;
            for (size_t x = 0; x < m_config.width; ++x)
            {
                const auto position = (x + 128 - offset) % 128;
                row[x] = position < 64 ? 81 : 41;
            }            
        }
        const auto width = m_frameLayout.width;
        const auto chromaWidth = width / 2 + width % 2;
        for (size_t y = 0; y < m_frameLayout.planes[1].rowCount; ++y)
        {
            uint8_t* uvRow = blockPtr + m_frameLayout.planes[1].offsetBytes + y * m_frameLayout.planes[1].strideBytes;
            for (size_t x = 0; x < chromaWidth; ++x)
            {
                const auto position = (2 * x + 128 - offset) % 128;
                const bool isRed = position < 64;

                uvRow[2 * x]     = isRed ? 90 : 240;  // U
                uvRow[2 * x + 1] = isRed ? 240 : 110; // V
            }
        }
    }
    else
    {
        // TODO: 暂时不实现其他格式的图像
    }
}
