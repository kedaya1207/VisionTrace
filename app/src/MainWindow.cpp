#include "vtrace/app/MainWindow.hpp"
#include "vtrace/render/CpuImageRenderer.hpp"

#include <QCloseEvent>
#include <QGridLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <stdexcept>
#include <utility>
#include <tracy/Tracy.hpp>

namespace vtrace::app
{
namespace
{
QIcon MakeLayoutIcon(int side)
{
    QPixmap image(32, 32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setPen(QPen(QColor("#b7c8da"), 2));
    const int step = 32 / side;
    for (int y = 0; y < side; ++y)
    {
        for (int x = 0; x < side; ++x)
        {
            painter.drawRect(x * step + 3, y * step + 3, step - 6, step - 6);
        }
    }
    return QIcon(image);
}

} // namespace

MainWindow::MainWindow(ChannelConfig config, QWidget* parent)
    : QWidget(parent), m_config(config), m_timer(this)
{
    this->InitUi();
    m_timer.setInterval(16);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &MainWindow::SlotRefreshFrame);
    this->ReplaceChannels(1, config.format, true);
}

MainWindow::~MainWindow()
{
    this->SetRunning(false);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    this->SetRunning(false);
    QWidget::closeEvent(event);
}

void MainWindow::InitUi()
{
    this->setWindowTitle(tr("VisionTrace  ·  实时监控"));
    this->setAttribute(Qt::WA_StyledBackground);
    this->setMinimumSize(640, 440);
    this->setObjectName("monitor");
    this->setStyleSheet(R"(
        QWidget#monitor { background: #0c1118; }
        QLabel, QPushButton { color: #d9e3ed; font: 13px "Microsoft YaHei UI"; }
        QLabel#brand { font: bold 21px "Segoe UI"; color: #f4f8fc; }
        QLabel#muted, QLabel#summary { color: #99aabd; }
        QLabel#drops, QLabel#summary { font-size: 12px; }
        QLabel#channel { color: #dae7f3; font: bold 13px "Segoe UI"; }
        QLabel#rate { color: #80ddce; font: 12px "Microsoft YaHei UI"; }
        QWidget#tile { background: #18222e; border: 1px solid #304050; }
        QWidget#controls { background: #141d28; border-radius: 6px; }
        QPushButton { background: #202c3a; border: 1px solid #304052;
                      border-radius: 4px; padding: 5px 10px; min-height: 18px; }
        QPushButton:hover { background: #304052; }
        QPushButton:checked { background: #153d3d; color: #72efd3; border-color: #2bbba2; }
        QPushButton#start:enabled { color: #09221f; background: #53dfbf; }
        QPushButton#stop:enabled { color: #ffb3ab; border-color: #8b5355; }
        QPushButton:disabled { color: #778496; background: #17212d; border-color: #243140; }
    )");

    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(14, 10, 14, 10);
    m_rootLayout->setSpacing(10);
    auto* header = new QHBoxLayout;
    auto* brand = new QLabel("VisionTrace", this);
    brand->setObjectName("brand");
    header->addWidget(brand);
    auto* subtitle = new QLabel(tr("  /  虚拟相机监控"), this);
    subtitle->setObjectName("muted");
    header->addWidget(subtitle);
    header->addStretch();
    auto* backend = new QLabel(tr("CPU 渲染    "), this);
    backend->setObjectName("muted");
    header->addWidget(backend);
    m_state = new QLabel(this);
    header->addWidget(m_state);
    m_rootLayout->addLayout(header);

    auto* controls = new QWidget(this);
    controls->setObjectName("controls");
    auto* bar = new QHBoxLayout(controls);
    bar->setContentsMargins(10, 8, 10, 8);
    bar->setSpacing(6);
    auto addButton = [&](const char* name, const QString& text, bool checkable)
    {
        auto* button = new QPushButton(text, controls);
        button->setObjectName(name);
        button->setCheckable(checkable);
        button->setCursor(Qt::PointingHandCursor);
        bar->addWidget(button);
        return button;
    };
    m_single = addButton("single", tr("单路"), true);
    m_single->setIcon(MakeLayoutIcon(1));
    m_quad = addButton("quad", tr("四路"), true);
    m_quad->setIcon(MakeLayoutIcon(2));
    bar->addSpacing(12);
    m_gray = addButton("gray", "Gray8", true);
    m_nv12 = addButton("nv12", "NV12", true);
    bar->addStretch();
    m_start = addButton("start", tr("启动"), false);
    m_stop = addButton("stop", tr("停止"), false);
    m_rootLayout->addWidget(controls);

    auto* footer = new QHBoxLayout;
    m_summary = new QLabel(this);
    m_summary->setObjectName("summary");
    m_drops = new QLabel(this);
    m_drops->setObjectName("drops");
    footer->addWidget(m_summary);
    footer->addStretch();
    footer->addWidget(m_drops);
    m_rootLayout->addLayout(footer);

    connect(m_single, &QPushButton::clicked, this, [this] { this->SelectMode(1, m_config.format); });
    connect(m_quad, &QPushButton::clicked, this, [this] { this->SelectMode(4, m_config.format); });
    connect(m_gray, &QPushButton::clicked, this, [this] { this->SelectMode(static_cast<int>(m_channelVec.size()), core::PixelFormat::Gray8); });
    connect(m_nv12, &QPushButton::clicked, this, [this] { this->SelectMode(static_cast<int>(m_channelVec.size()), core::PixelFormat::NV12); });
    connect(m_start, &QPushButton::clicked, this, [this] { this->SetRunning(true); });
    connect(m_stop, &QPushButton::clicked, this, [this] { this->SetRunning(false); });
}

void MainWindow::StartChannels(std::vector<ChannelView>& channelVec)
{
    try
    {
        for (auto& view : channelVec)
        {
            if (!view.session->Start())
            {
                throw std::runtime_error("Channel startup failed");
            }
        }
    }
    catch (...)
    {
        for (auto& view : channelVec)
        {
            view.session->Stop();
        }
        throw;
    }
}

void MainWindow::ReplaceChannels(int count, core::PixelFormat format, bool start)
{
    if (m_config.fps > 1'000'000'000)
    {
        throw std::invalid_argument("Frame period must be at least one nanosecond");
    }
    auto config = m_config;
    config.format = format;

    // Stage the new widgets and sessions before disturbing the active preview.
    // Reverse destruction order keeps renderers alive until all sessions stop.
    auto panel = std::make_unique<QWidget>();
    std::vector<ChannelView> channelVec;
    auto* grid = new QGridLayout(panel.get());
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(10);
    channelVec.reserve(count);
    for (int i = 0; i < count; ++i)
    {
        auto* tile = new QWidget(panel.get());
        tile->setObjectName("tile");
        auto* layout = new QVBoxLayout(tile);
        layout->setContentsMargins(1, 1, 1, 1);
        layout->setSpacing(0);
        auto* title = new QHBoxLayout;
        title->setContentsMargins(10, 6, 10, 6);
        auto* number = new QLabel(QString("CH  %1").arg(i + 1, 2, 10, QLatin1Char('0')), tile);
        number->setObjectName("channel");
        title->addWidget(number);
        title->addSpacing(6);
        auto* rate = new QLabel(tile);
        rate->setObjectName("rate");
        rate->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        rate->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        title->addWidget(rate, 1);
        layout->addLayout(title);

        auto* renderer = new render::CpuImageRenderer(tile);
        renderer->setObjectName(QString("preview%1").arg(i + 1));
        auto session = std::make_unique<ChannelSession>(config, renderer);
        layout->addWidget(session->AsWidget(), 1);
        grid->addWidget(tile, i / 2, i % 2);
        auto* detail = new QLabel(tile);
        detail->setObjectName("metrics");
        detail->setContentsMargins(8, 3, 8, 4);
        detail->setStyleSheet("color: #b7c8da; font-size: 11px;");
        detail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        layout->addWidget(detail);
        channelVec.push_back({std::move(session), rate, detail, &renderer->Stats()});
    }
    if (start)
    {
        StartChannels(channelVec);
    }

    m_timer.stop();
    m_channelVec.clear();
    delete m_panel;
    m_panel = panel.release();
    m_rootLayout->insertWidget(2, m_panel, 1);
    m_channelVec = std::move(channelVec);
    m_config = config;
    if (start)
    {
        m_sampleClock.start();
        m_timer.start();
    }
    this->SyncControls();
}

void MainWindow::SelectMode(int count, core::PixelFormat format)
{
    if (count == static_cast<int>(m_channelVec.size()) && format == m_config.format)
    {
        this->SyncSelection();
        return;
    }
    try
    {
        this->ReplaceChannels(count, format, m_timer.isActive());
    }
    catch (const std::exception& error)
    {
        this->SyncSelection();
        QMessageBox::warning(this, tr("切换失败，已保留原通道"), QString::fromUtf8(error.what()));
    }
}

void MainWindow::SetRunning(bool running)
{
    if (running == m_timer.isActive())
    {
        return;
    }
    if (running)
    {
        try
        {
            StartChannels(m_channelVec);
        }
        catch (const std::exception& error)
        {
            QMessageBox::warning(this, tr("启动失败"), QString::fromUtf8(error.what()));
            return;
        }
        m_sampleClock.start();
        m_timer.start();
    }
    else
    {
        m_timer.stop();
        for (auto& view : m_channelVec)
        {
            view.session->Stop();
        }
    }
    this->SyncControls();
}

void MainWindow::SyncSelection()
{
    m_single->setChecked(m_channelVec.size() == 1);
    m_quad->setChecked(m_channelVec.size() == 4);
    m_gray->setChecked(m_config.format == core::PixelFormat::Gray8);
    m_nv12->setChecked(m_config.format == core::PixelFormat::NV12);
}

void MainWindow::SyncControls()
{
    this->SyncSelection();
    const bool running = m_timer.isActive();
    m_start->setEnabled(!running);
    m_stop->setEnabled(running);
    m_state->setStyleSheet(running ? "color: #53dfbf;" : "color: #afbbc9;");
    m_state->setText(running ? tr("●  运行中") : tr("●  已停止"));
    m_summary->setText(tr("%1 路    ·    %2 × %3    ·    目标 %4 FPS")
        .arg(m_channelVec.size()).arg(m_config.width).arg(m_config.height).arg(m_config.fps));
    this->RefreshStats();
}

MainWindow::ChannelMetrics MainWindow::ReadChannel(std::size_t index, std::uint64_t cursor) const
{
    const auto& view = m_channelVec.at(index);
    return {view.session->GetStatsSnapshot(), view.renderStats->ReadSince(cursor)};
}

void MainWindow::RefreshStats()
{
    const bool running = m_timer.isActive();
    const auto elapsed = running ? m_sampleClock.restart() : 0;
    std::uint64_t poolDrops = 0;
    std::uint64_t queueDrops = 0;
    for (std::size_t i = 0; i < m_channelVec.size(); ++i)
    {
        auto& view = m_channelVec[i];
        const auto metrics = this->ReadChannel(i, view.lastPainted);
        const auto& stats = metrics.pipeline;
        const auto& preview = metrics.preview;
        poolDrops += stats.poolDropCount;
        queueDrops += stats.queueDropCount;
        const auto rate = [elapsed](std::uint64_t count)
        {
            return elapsed < 500 ? QStringLiteral("—") :
                QString::number(1000.0 * static_cast<double>(count) / static_cast<double>(elapsed), 'f', 1);
        };
        const auto submitted = preview.submitted - view.lastSubmitted;
        const auto timing = render::MeasureLatency(preview.sampleVec);
        const auto conversion = submitted ? static_cast<double>(preview.conversionNs - view.lastConversionNs) / 1e6 / static_cast<double>(submitted) : 0.0;
        view.rateLabel->setText(running ? tr("采集 %1   提交 %2   绘制 %3 FPS")
            .arg(rate(stats.captured - view.lastCaptured), rate(submitted), rate(preview.painted - view.lastPainted)) : tr("已停止"));
        const auto percent = [&](double ms)
        {
            return !running || preview.sampleVec.empty() || preview.lostSamples ? QStringLiteral("—") : QString::number(ms, 'f', 1);
        };
        view.detailLabel->setText(tr("转换 %1 ms    P99 %2 ms    覆盖 %3\n池 %4/%5 可用    池丢 %6    队丢 %7    漏拍 %8")
            .arg(running && submitted ? QString::number(conversion, 'f', 2) : QStringLiteral("—"))
            .arg(percent(timing.p99)).arg(stats.previewOverwrites).arg(stats.poolAvailable).arg(stats.poolCapacity)
            .arg(stats.poolDropCount).arg(stats.queueDropCount).arg(stats.skippedPeriods));
        view.detailLabel->setToolTip(tr("帧生成至绘制完成 (ms)   P50 %1   P95 %2   P99 %3\n最近算法耗时 %4 µs   本次绘制样本 %5")
            .arg(percent(timing.p50), percent(timing.p95), percent(timing.p99)).arg(stats.lastProcessingUs).arg(preview.sampleVec.size()));
        view.lastCaptured = stats.captured;
        view.lastSubmitted = preview.submitted;
        view.lastPainted = preview.painted;
        view.lastConversionNs = preview.conversionNs;
    }
    m_drops->setText(tr("池耗尽丢帧  %1      队列丢帧  %2").arg(poolDrops).arg(queueDrops));
}

void MainWindow::SlotRefreshFrame()
{
    FrameMark;
    ZoneScopedN("GUI.RefreshAll");
    for (auto& view : m_channelVec)
    {
        view.session->RefreshFrame();
    }
    if (m_sampleClock.elapsed() >= 1000)
    {
        this->RefreshStats();
    }
}
} // namespace vtrace::app
