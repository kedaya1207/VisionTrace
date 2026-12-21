#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>

#include <QApplication>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QPointer>
#include <QTimer>
#include <gtest/gtest.h>
#ifdef _WIN32
#include <Windows.h>
#endif

#include "vtrace/app/MainWindow.hpp"
#include "vtrace/core/FrameMemoryPool.hpp"
#include "vtrace/render/CpuImageRenderer.hpp"

namespace
{
using namespace std::chrono_literals;
using vtrace::app::MainWindow;
using vtrace::core::FrameLayout;
using vtrace::core::FrameMemoryPool;
using vtrace::core::PixelFormat;
using vtrace::core::VideoFrame;
using vtrace::render::CpuImageRenderer;

QImage Paint(QWidget& widget)
{
    QImage output(widget.size(), QImage::Format_RGB32);
    output.fill(Qt::magenta);
    widget.render(&output);
    return output;
}

// The oracle uses fixed BT.601 limited-range colors, not the renderer's matrix.
struct Color
{
    std::uint8_t y;
    std::uint8_t u;
    std::uint8_t v;
    QRgb rgb;
};

const Color g_colorArray[] = {
    {81, 90, 240, qRgb(255, 0, 0)},
    {41, 240, 110, qRgb(0, 0, 255)},
    {16, 128, 128, qRgb(0, 0, 0)},
    {235, 128, 128, qRgb(255, 255, 255)}
};

QRgb Expected(PixelFormat format, int x, int y)
{
    if (format == PixelFormat::Gray8)
    {
        const int value = (3 * x + 7 * y) % 251;
        return qRgb(value, value, value);
    }
    return g_colorArray[(x / 2 + y / 2) % 4].rgb;
}

void SubmitAndRecycle(CpuImageRenderer& renderer, PixelFormat format, int width, int height)
{
    const auto layout = FrameLayout::CalculateFrameLayout(width, height, format, 256);
    ASSERT_TRUE(layout);
    const auto pool = FrameMemoryPool::Create(layout->totalBytes, 1, 256);
    ASSERT_TRUE(pool);
    {
        auto block = pool->AcquireBlock();
        ASSERT_TRUE(block);
        std::fill_n(block.get(), pool->BlockSize(), std::uint8_t{0xCD});
        for (int y = 0; y < height; ++y)
        {
            auto* row = block.get() + y * layout->planes[0].strideBytes;
            for (int x = 0; x < width; ++x)
            {
                if (format == PixelFormat::Gray8)
                {
                    row[x] = static_cast<std::uint8_t>((3 * x + 7 * y) % 251);
                    continue;
                }
                const auto& color = g_colorArray[(x / 2 + y / 2) % 4];
                row[x] = color.y;
                if (x % 2 == 0 && y % 2 == 0)
                {
                    const auto& plane = layout->planes[1];
                    auto* uv = block.get() + plane.offsetBytes + (y / 2) * plane.strideBytes;
                    uv[x] = color.u;
                    uv[x + 1] = color.v;
                }
            }
        }
        auto frame = VideoFrame::BindBuffer(std::move(block), pool->BlockSize(), *layout, 1, 0);
        ASSERT_TRUE(frame);
        renderer.RenderPacket({std::move(*frame), {}});
    }
    // Reuse and overwrite the source before the deferred paint.
    auto recycled = pool->AcquireBlock();
    ASSERT_TRUE(recycled);
    std::fill_n(recycled.get(), pool->BlockSize(), std::uint8_t{0xEE});
}

void CheckPixels(CpuImageRenderer& renderer, PixelFormat format, int width, int height)
{
    renderer.resize(width, height);
    ASSERT_NO_FATAL_FAILURE(SubmitAndRecycle(renderer, format, width, height));
    const auto image = Paint(renderer);
    for (int y = 0; y < height; ++y)
    {
        const auto* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < width; ++x)
        {
            const auto expected = Expected(format, x, y);
            if (row[x] != expected)
            {
                FAIL() << "Pixel (" << x << ", " << y << ") actual=" << row[x] << " expected=" << expected;
            }
        }
    }
}

TEST(RenderStatsTest, CoalescesSubmissionsIgnoresRepaintsAndInvalidatesPendingOnClear)
{
    vtrace::render::RenderStats stats;
    stats.Submit(10, 2);
    stats.Submit(20, 3);
    stats.Paint(40, 45);
    stats.Paint(50, 55);
    stats.Submit(60, 4);
    stats.Clear();
    stats.Paint(70, 75);
    const auto sample = stats.ReadSince(0);
    EXPECT_EQ(sample.submitted, 3u);
    EXPECT_EQ(sample.painted, 1u);
    EXPECT_EQ(sample.conversionNs, 9);
    ASSERT_EQ(sample.sampleVec.size(), 1u);
    EXPECT_EQ(sample.sampleVec[0].latencyNs, 25);
    EXPECT_EQ(sample.sampleVec[0].drawNs, 5);
    EXPECT_TRUE(stats.ReadSince(sample.painted).sampleVec.empty());
}

TEST(RenderStatsTest, ComputesNearestRankAndReportsCursorOverrun)
{
    vtrace::render::RenderStats stats;
    for (int i = 1; i <= 300; ++i)
    {
        stats.Submit(1000, 1);
        stats.Paint(1010, 1000 + i * 1'000'000);
    }
    const auto window = stats.ReadSince(200);
    ASSERT_EQ(window.sampleVec.size(), 100u);
    EXPECT_EQ(window.lostSamples, 0u);
    const auto latency = vtrace::render::MeasureLatency(window.sampleVec);
    EXPECT_DOUBLE_EQ(latency.p50, 250.0);
    EXPECT_DOUBLE_EQ(latency.p95, 295.0);
    EXPECT_DOUBLE_EQ(latency.p99, 299.0);
    const auto stale = stats.ReadSince(0);
    EXPECT_EQ(stale.lostSamples, 44u);
    ASSERT_EQ(stale.sampleVec.size(), 256u);
    EXPECT_EQ(stale.sampleVec.front().latencyNs, 45'000'000);
}

TEST(CpuImageRendererTest, CountsOnlyPaintedSubmissionsAndIgnoresResize)
{
    CpuImageRenderer renderer;
    renderer.resize(64, 32);
    ASSERT_NO_FATAL_FAILURE(SubmitAndRecycle(renderer, PixelFormat::Gray8, 64, 32));
    ASSERT_NO_FATAL_FAILURE(SubmitAndRecycle(renderer, PixelFormat::NV12, 64, 32));
    EXPECT_EQ(renderer.Stats().ReadSince(0).submitted, 2u);
    EXPECT_EQ(renderer.Stats().ReadSince(0).painted, 0u);
    Paint(renderer);
    renderer.resize(80, 40);
    Paint(renderer);
    EXPECT_EQ(renderer.Stats().ReadSince(0).painted, 1u);
}

TEST(CpuImageRendererTest, Gray8PaddedRowsOutlivePool)
{
    CpuImageRenderer renderer;
    ASSERT_EQ(renderer.AsWidget(), &renderer);
    CheckPixels(renderer, PixelFormat::Gray8, 1918, 1080);
}

TEST(CpuImageRendererTest, OddNv12UsesCorrectUvOrderAndLastChromaPair)
{
    CpuImageRenderer renderer;
    CheckPixels(renderer, PixelFormat::NV12, 1919, 1081);
}

TEST(CpuImageRendererTest, SwitchesFormatAndSizeFiftyTimes)
{
    CpuImageRenderer renderer;
    for (int i = 0; i < 50; ++i)
    {
        SCOPED_TRACE(i);
        ASSERT_NO_FATAL_FAILURE(CheckPixels(renderer, i % 2 ? PixelFormat::NV12 : PixelFormat::Gray8, 65 + (i / 2) % 2, 33));
    }
}

TEST(CpuImageRendererTest, LetterboxesPillarboxesAndClears)
{
    CpuImageRenderer renderer;
    renderer.resize(80, 80);
    EXPECT_EQ(Paint(renderer).pixel(40, 40), qRgb(0, 0, 0));
    ASSERT_NO_FATAL_FAILURE(SubmitAndRecycle(renderer, PixelFormat::NV12, 4, 2));
    const auto square = Paint(renderer);
    EXPECT_EQ(square.pixel(0, 19), qRgb(0, 0, 0));
    EXPECT_EQ(square.pixel(0, 20), qRgb(255, 0, 0));
    EXPECT_EQ(square.pixel(79, 59), qRgb(0, 0, 255));
    EXPECT_EQ(square.pixel(79, 60), qRgb(0, 0, 0));
    renderer.resize(120, 40);
    const auto wide = Paint(renderer);
    EXPECT_EQ(wide.pixel(19, 0), qRgb(0, 0, 0));
    EXPECT_EQ(wide.pixel(20, 0), qRgb(255, 0, 0));
    EXPECT_EQ(wide.pixel(99, 0), qRgb(0, 0, 255));
    EXPECT_EQ(wide.pixel(100, 0), qRgb(0, 0, 0));
    renderer.Clear();
    const auto empty = Paint(renderer);
    QImage black(empty.size(), empty.format());
    black.fill(Qt::black);
    EXPECT_TRUE(empty == black);
}

void CheckLiveWindow(vtrace::app::ChannelConfig config)
{
    MainWindow window(config);
    window.resize(800, 600);
    window.show();
    auto* preview = window.findChild<QWidget*>("preview1");
    ASSERT_TRUE(preview);
    const auto first = config.format == PixelFormat::Gray8 ? qRgb(32, 32, 32) : qRgb(255, 0, 0);
    const auto second = config.format == PixelFormat::Gray8 ? qRgb(224, 224, 224) : qRgb(0, 0, 255);
    QImage previous;
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline)
    {
        QApplication::processEvents();
        const auto image = Paint(*preview);
        const auto size = QSize(640, 480).scaled(image.size(), Qt::KeepAspectRatio);
        const int left = (image.width() - size.width()) / 2;
        const auto a = image.pixel(left, image.height() / 2);
        const auto b = image.pixel(left + size.width() / 10, image.height() / 2);
        if ((a == first && b == second) || (a == second && b == first))
        {
            if (!previous.isNull() && previous != image)
            {
                ASSERT_TRUE(window.close());
                return;
            }
            previous = image;
        }
        std::this_thread::sleep_for(3ms);
    }
    FAIL() << "Expected at least two distinct stripe frames";
}

TEST(MainWindowTest, DisplaysMovingGray8AndNv12ThroughRealPipeline)
{
    vtrace::app::ChannelConfig config;
    config.format = PixelFormat::Gray8;
    ASSERT_NO_FATAL_FAILURE(CheckLiveWindow(config));
    config.format = PixelFormat::NV12;
    ASSERT_NO_FATAL_FAILURE(CheckLiveWindow(config));
}

TEST(ChannelSessionTest, RejectsMissingRendererAndCanRestartAfterDuplicateStart)
{
    const vtrace::app::ChannelConfig config;
    EXPECT_THROW((void)vtrace::app::ChannelSession(config, nullptr), std::invalid_argument);
    CpuImageRenderer renderer;
    vtrace::app::ChannelSession session(config, &renderer);
    EXPECT_EQ(session.AsWidget(), &renderer);
    ASSERT_TRUE(session.Start());
    EXPECT_FALSE(session.Start());
    session.Stop();
    ASSERT_TRUE(session.Start());
    session.Stop();
}

bool WaitForPreviews(MainWindow& window, int count, PixelFormat format)
{
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline)
    {
        QApplication::processEvents();
        int ready = 0;
        for (int i = 1; i <= count; ++i)
        {
            auto* preview = window.findChild<QWidget*>(QString("preview%1").arg(i));
            if (!preview || !preview->isVisible())
            {
                continue;
            }
            const auto image = Paint(*preview);
            const auto* row = reinterpret_cast<const QRgb*>(image.constScanLine(image.height() / 2));
            const auto a = format == PixelFormat::Gray8 ? qRgb(32, 32, 32) : qRgb(255, 0, 0);
            const auto b = format == PixelFormat::Gray8 ? qRgb(224, 224, 224) : qRgb(0, 0, 255);
            if (std::find(row, row + image.width(), a) != row + image.width() &&
                std::find(row, row + image.width(), b) != row + image.width())
            {
                ++ready;
            }
        }
        if (ready == count)
        {
            return true;
        }
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

TEST(MainWindowTest, SwitchesFourLiveChannelsAndRestartsWhilePreservingSelection)
{
    MainWindow window;
    window.resize(1000, 760);
    window.show();
    auto* quad = window.findChild<QPushButton*>("quad");
    auto* single = window.findChild<QPushButton*>("single");
    auto* gray = window.findChild<QPushButton*>("gray");
    auto* nv12 = window.findChild<QPushButton*>("nv12");
    auto* start = window.findChild<QPushButton*>("start");
    auto* stop = window.findChild<QPushButton*>("stop");
    ASSERT_TRUE(quad && single && gray && nv12 && start && stop);
    ASSERT_TRUE(single->isChecked() && nv12->isChecked());
    QPointer<QWidget> original = window.findChild<QWidget*>("preview1");
    ASSERT_TRUE(original);
    quad->click();
    EXPECT_TRUE(original.isNull());
    ASSERT_TRUE(WaitForPreviews(window, 4, PixelFormat::NV12));
    ASSERT_EQ(window.findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly).size(), 1);
    const auto rateList = window.findChildren<QLabel*>("rate");
    ASSERT_EQ(rateList.size(), 4);
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    auto sampled = [&]
    {
        return std::all_of(rateList.begin(), rateList.end(), [](QLabel* label)
        {
            return label->text().contains('.') && !label->text().endsWith(" 0.0 FPS");
        });
    };
    while (!sampled() && std::chrono::steady_clock::now() < deadline)
    {
        QApplication::processEvents();
        std::this_thread::sleep_for(5ms);
    }
    EXPECT_TRUE(sampled());
    for (std::size_t i = 0; i < 4; ++i)
    {
        const auto report = window.ReadChannel(i, 0);
        EXPECT_EQ(report.pipeline.poolCapacity, 8u);
        EXPECT_LE(report.pipeline.poolAvailable, 8u);
        EXPECT_GE(report.pipeline.captured, report.preview.submitted);
        EXPECT_GE(report.preview.submitted, report.preview.painted);
        ASSERT_FALSE(report.preview.sampleVec.empty());
        EXPECT_GT(report.preview.sampleVec.back().latencyNs, 0);
    }
    gray->click();
    ASSERT_TRUE(WaitForPreviews(window, 4, PixelFormat::Gray8));
    stop->click();
    EXPECT_TRUE(start->isEnabled() && !stop->isEnabled());
    for (int i = 1; i <= 4; ++i)
    {
        auto* preview = window.findChild<QWidget*>(QString("preview%1").arg(i));
        ASSERT_TRUE(preview);
        const auto image = Paint(*preview);
        QImage black(image.size(), image.format());
        black.fill(Qt::black);
        EXPECT_TRUE(image == black);
    }
    nv12->click();
    EXPECT_TRUE(start->isEnabled() && !stop->isEnabled());
    start->click();
    ASSERT_TRUE(WaitForPreviews(window, 4, PixelFormat::NV12));
    single->click();
    ASSERT_TRUE(WaitForPreviews(window, 1, PixelFormat::NV12));
    EXPECT_FALSE(window.findChild<QWidget*>("preview2"));
    EXPECT_TRUE(window.close());
    EXPECT_FALSE(window.findChild<QTimer*>()->isActive());
}


TEST(MainWindowTest, RejectsBadConfigurationAndRecovers)
{
    vtrace::app::ChannelConfig config;
    config.width = 0;
    EXPECT_THROW((void)MainWindow(config), std::runtime_error);
    config.width = 64;
    config.poolBlockCount = 0;
    EXPECT_THROW((void)MainWindow(config), std::invalid_argument);
    config.poolBlockCount = 8;
    config.queueCapacity = 3;
    EXPECT_THROW((void)MainWindow(config), std::invalid_argument);
    config.queueCapacity = 4;
    config.fps = 0;
    EXPECT_THROW((void)MainWindow(config), std::invalid_argument);
    config.fps = 60;
    EXPECT_NO_THROW((void)MainWindow(config));
}

TEST(MainWindowTest, ClosingLastWindowExitsEventLoopAndReleasesChildren)
{
    QPointer<QTimer> timer;
    QPointer<QWidget> renderer;
    {
        MainWindow window;
        timer = window.findChild<QTimer*>();
        renderer = window.findChild<QWidget*>("preview1");
        ASSERT_TRUE(timer && renderer);
        window.show();
        QApplication::setQuitOnLastWindowClosed(true);
        QTimer watchdog;
        watchdog.setSingleShot(true);
        QObject::connect(&watchdog, &QTimer::timeout, [] { QApplication::exit(2); });
        watchdog.start(5000);
        QTimer::singleShot(150, &window, &QWidget::close);
        const int result = QApplication::exec();
        QApplication::setQuitOnLastWindowClosed(false);
        EXPECT_EQ(result, 0);
        EXPECT_FALSE(window.isVisible());
    }
    EXPECT_TRUE(timer.isNull());
    EXPECT_TRUE(renderer.isNull());
}

TEST(MainWindowTest, ClosesAndDestroysOneHundredWindowsDuringLowFpsWait)
{
    vtrace::app::ChannelConfig config;
    config.width = 64;
    config.height = 32;
    config.fps = 1;
    auto cycle = [&](bool warm = false)
    {
        auto window = std::make_unique<MainWindow>(config);
        QPointer<QTimer> timer = window->findChild<QTimer*>();
        ASSERT_TRUE(timer && timer->isActive());
        window->show();
        QApplication::processEvents();
        if (warm)
        {
            // Exercise the first scaled paint before sampling process-wide handles.
            const auto deadline = std::chrono::steady_clock::now() + 3s;
            while (!window->ReadChannel(0, 0).preview.painted && std::chrono::steady_clock::now() < deadline)
            {
                QApplication::processEvents();
                std::this_thread::sleep_for(1ms);
            }
            ASSERT_GT(window->ReadChannel(0, 0).preview.painted, 0u);
        }
        std::this_thread::sleep_for(2ms);
        ASSERT_TRUE(window->close());
        window.reset();
        EXPECT_TRUE(timer.isNull());
        QApplication::processEvents();
    };
    ASSERT_NO_FATAL_FAILURE(cycle(true));
#ifdef _WIN32
    // Sample only after the first windows have initialized process-wide caches.
    ASSERT_NO_FATAL_FAILURE(cycle());
    ASSERT_NO_FATAL_FAILURE(cycle());
    DWORD before = 0;
    ASSERT_NE(::GetProcessHandleCount(::GetCurrentProcess(), &before), FALSE);
#endif
    for (int i = 0; i < 100; ++i)
    {
        SCOPED_TRACE(i);
        ASSERT_NO_FATAL_FAILURE(cycle());
    }
#ifdef _WIN32
    DWORD after = 0;
    ASSERT_NE(::GetProcessHandleCount(::GetCurrentProcess(), &after), FALSE);
    ::testing::Test::RecordProperty("handlesBefore", static_cast<int>(before));
    ::testing::Test::RecordProperty("handlesAfter", static_cast<int>(after));
    EXPECT_EQ(after, before);
#endif
}
} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    ::testing::InitGoogleTest(&argc, argv);
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    return RUN_ALL_TESTS();
}
