#pragma once

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>
#include <cstdint>
#include <memory>
#include <vector>
#include "vtrace/app/ChannelSession.hpp"
#include "vtrace/render/RenderStats.hpp"

class QCloseEvent;
class QLabel;
class QPushButton;
class QVBoxLayout;

namespace vtrace::app
{
class MainWindow : public QWidget
{
    Q_OBJECT

public:
    explicit MainWindow(ChannelConfig config = {}, QWidget* parent = nullptr);
    ~MainWindow() override;

    struct ChannelMetrics
    {
        core::ChannelStatsSnapshot pipeline;
        render::RenderSnapshot preview;
    };
    [[nodiscard]] ChannelMetrics ReadChannel(std::size_t index, std::uint64_t cursor) const;

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void SlotRefreshFrame();

private:
    struct ChannelView
    {
        std::unique_ptr<ChannelSession> session;
        QLabel* rateLabel;
        QLabel* detailLabel;
        const render::RenderStats* renderStats;
        std::uint64_t lastCaptured = 0;
        std::uint64_t lastSubmitted = 0;
        std::uint64_t lastPainted = 0;
        std::int64_t lastConversionNs = 0;
    };

    void InitUi();
    void ReplaceChannels(int count, core::PixelFormat format, bool start);
    void SelectMode(int count, core::PixelFormat format);
    static void StartChannels(std::vector<ChannelView>& channelVec);
    void SetRunning(bool running);
    void SyncSelection();
    void SyncControls();
    void RefreshStats();

    ChannelConfig m_config;
    QTimer m_timer;
    QElapsedTimer m_sampleClock;
    QVBoxLayout* m_rootLayout = nullptr;
    QWidget* m_panel = nullptr;
    QLabel* m_state = nullptr;
    QLabel* m_summary = nullptr;
    QLabel* m_drops = nullptr;
    QPushButton* m_single = nullptr;
    QPushButton* m_quad = nullptr;
    QPushButton* m_gray = nullptr;
    QPushButton* m_nv12 = nullptr;
    QPushButton* m_start = nullptr;
    QPushButton* m_stop = nullptr;
    std::vector<ChannelView> m_channelVec;
};
} // namespace vtrace::app
