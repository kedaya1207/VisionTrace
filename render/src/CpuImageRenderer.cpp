#include "vtrace/render/CpuImageRenderer.hpp"
#include "vtrace/core/PixelFormat.hpp"
#include <climits>
#include <QPainter>
#include <cstring>
#include <algorithm>
#include "vtrace/core/Clock.hpp"
#include <tracy/Tracy.hpp>

namespace
{
QRgb ConvertYuvToRgb(int y, int u, int v) noexcept
{
    int c = y - 16;
    int d = u - 128;
    int e = v - 128;
    int r = std::clamp((298 * c + 409 * e + 128) / 256, 0, 255);
    int g = std::clamp((298 * c - 100 * d - 208 * e + 128) / 256, 0, 255);
    int b = std::clamp((298 * c + 516 * d + 128) / 256, 0, 255);
    return qRgb(r, g, b);
}
}// namespace

vtrace::render::CpuImageRenderer::CpuImageRenderer(QWidget* parent)
    : QWidget(parent)
{

}

void vtrace::render::CpuImageRenderer::RenderPacket(const core::RenderPacket& packet) 
{
    ZoneScopedN("CPU.Submit");
    const auto& frame = packet.videoFrame;
    const auto width = frame.Width();
    const auto height = frame.Height();
    const auto format = frame.Format();
    if (width > INT_MAX || height > INT_MAX)
    {
        return;
    }
    const auto imageWidth = static_cast<int>(width);
    const auto imageHeight = static_cast<int>(height);
    if (format == core::PixelFormat::Gray8)
    {
        const auto& planesData = frame.GetPlaneView(0);
        if (planesData == std::nullopt)
        {
            return;
        }
        if (m_image.isNull() || 
            m_image.width() != imageWidth || m_image.height() != imageHeight || m_image.format() != QImage::Format_Grayscale8)
        {
            m_image = QImage(imageWidth, imageHeight, QImage::Format_Grayscale8);
            if (m_image.isNull())
            {
                return;
            }
        }
        ZoneScopedN("CPU.Gray8Copy");
        const auto startNs = core::Clock::NowNs();
        for (int y = 0; y < imageHeight; ++y)
        {
            const auto* src = planesData->data + y * planesData->strideBytes;
            auto* dst = m_image.scanLine(y);
            std::memcpy(dst, src, imageWidth);
        }
        m_stats.Submit(frame.TimeStamp(), core::Clock::NowNs() - startNs);
        this->update();
    } 
    else if (format == core::PixelFormat::NV12)
    {
        const auto yPlane = frame.GetPlaneView(0);
        const auto uvPlane = frame.GetPlaneView(1);
        if (yPlane == std::nullopt || uvPlane == std::nullopt)
        {
            return;
        }
        if (m_image.isNull() || 
            m_image.width() != imageWidth || m_image.height() != imageHeight || m_image.format() != QImage::Format_RGB32)
        {
            m_image = QImage(imageWidth, imageHeight, QImage::Format_RGB32);
            if (m_image.isNull())
            {
                return;
            }
        }
        ZoneScopedN("CPU.NV12ToRGB32");
        const auto startNs = core::Clock::NowNs();
        for (int y = 0; y < imageHeight; ++y)
        {
            const auto* yRow = yPlane->data + y * yPlane->strideBytes;
            const auto* uvRow = uvPlane->data + (y / 2) * uvPlane->strideBytes;
            auto* dstRow = reinterpret_cast<QRgb*>(m_image.scanLine(y));
            for (int x = 0; x < imageWidth; ++x)
            {
                const int Y = yRow[x];
                const int uvIndex = (x / 2) * 2;
                const int U = uvRow[uvIndex];
                const int V = uvRow[uvIndex + 1];
                dstRow[x] = ConvertYuvToRgb(Y, U, V);
            }
        }
        m_stats.Submit(frame.TimeStamp(), core::Clock::NowNs() - startNs);
        this->update();
    }   
}

void vtrace::render::CpuImageRenderer::Clear() 
{
    m_stats.Clear();
    m_image = QImage();
    this->update();
}

QWidget* vtrace::render::CpuImageRenderer::AsWidget()
{
    return this;
}

void vtrace::render::CpuImageRenderer::paintEvent(QPaintEvent* event) 
{
    Q_UNUSED(event);
    ZoneScopedN("CPU.Paint");
    const auto startNs = core::Clock::NowNs();
    QPainter painter(this);
    const QRect& rect = this->rect();
    painter.fillRect(rect, Qt::black);// 统一绘制黑色背景
    if (m_image.isNull())
    {
        return;
    }
    const auto scaledSize = m_image.size().scaled(this->size(), Qt::KeepAspectRatio);
    auto startX = std::max(0, (rect.width() - scaledSize.width()) / 2);
    auto startY = std::max(0, (rect.height() - scaledSize.height()) / 2);
    painter.drawImage(QRect(startX, startY, scaledSize.width(), scaledSize.height()), m_image);
    painter.end();
    m_stats.Paint(startNs, core::Clock::NowNs());
}
