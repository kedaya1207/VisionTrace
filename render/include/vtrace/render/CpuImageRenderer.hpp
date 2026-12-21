#pragma once
#include <QWidget>
#include <QImage>
#include "vtrace/render/RenderStats.hpp"
#include "vtrace/render/IVideoRenderer.hpp"

namespace vtrace::render
{
class CpuImageRenderer : public QWidget, public IVideoRenderer
{
public:
    explicit CpuImageRenderer(QWidget* parent = nullptr);

    void RenderPacket(const core::RenderPacket& packet) override;
    void Clear() override;
    QWidget* AsWidget() override;
    [[nodiscard]] const RenderStats& Stats() const noexcept { return m_stats; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QImage m_image;
    RenderStats m_stats;
};
} // namespace vtrace::render
