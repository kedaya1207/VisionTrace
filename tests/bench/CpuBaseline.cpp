#include <QApplication>
#include <stdexcept>
#include <QFile>
#include <QPushButton>
#include <QTextStream>
#include <Windows.h>
#include <Psapi.h>
#include <array>
#include <tracy/Tracy.hpp>
#include "vtrace/app/MainWindow.hpp"
#include "vtrace/core/Clock.hpp"

namespace
{
std::uint64_t CpuTime100ns()
{
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
    {
        throw std::runtime_error("GetProcessTimes failed");
    }
    const auto ticks = [](FILETIME time)
    {
        return (std::uint64_t{time.dwHighDateTime} << 32) | time.dwLowDateTime;
    };
    return ticks(kernel) + ticks(user);
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    vtrace::app::ChannelConfig config;
    config.width = 1920;
    config.height = 1080;
    config.fps = 60;
    config.format = vtrace::core::PixelFormat::NV12;
    vtrace::app::MainWindow window(config);
    window.resize(1280, 800);
    auto* quad = window.findChild<QPushButton*>("quad");
    if (!quad)
    {
        return 2;
    }
    quad->click();
    window.setAttribute(Qt::WA_TransparentForMouseEvents);
    window.setWindowTitle("VisionTrace CPU baseline | 4 x 1080p60 | NV12");
    window.show();
    QFile counts("counts.csv");
    QFile frames("frames.csv");
    if (!counts.open(QIODevice::WriteOnly) || !frames.open(QIODevice::WriteOnly))
    {
        return 3;
    }
    QTextStream totals(&counts);
    QTextStream samples(&frames);
    totals << "ns,cpu100ns,cores,rss,ch,captured,submit,paint,conversionNs,poolDrop,queueDrop,skip,overwrite,free,procUs\n";
    samples << "ch,ns,latencyNs,drawNs\n";
    std::array<std::uint64_t, 4> cursorArray{};
    std::int64_t start = 0;
    QTimer timer;
    timer.setTimerType(Qt::PreciseTimer);
    QObject::connect(&timer, &QTimer::timeout, &window, [&]
    {
        const auto now = vtrace::core::Clock::NowNs();
        const auto cpu = CpuTime100ns();
        const bool warm = !start;
        if (warm)
        {
            start = now;
            TracyMessageL("Measurement begin");
            timer.setInterval(1000);
        }
        PROCESS_MEMORY_COUNTERS memory{};
        if (!GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)))
        {
            app.exit(4);
            return;
        }
        for (std::size_t i = 0; i < cursorArray.size(); ++i)
        {
            const auto report = window.ReadChannel(i, cursorArray[i]);
            const auto& p = report.pipeline;
            const auto& r = report.preview;
            cursorArray[i] = r.painted;
            totals << now << ',' << cpu << ',' << GetActiveProcessorCount(ALL_PROCESSOR_GROUPS) << ','
                   << memory.WorkingSetSize << ',' << i + 1 << ',' << p.captured << ',' << r.submitted << ','
                   << r.painted << ',' << r.conversionNs << ',' << p.poolDropCount << ',' << p.queueDropCount
                   << ',' << p.skippedPeriods << ',' << p.previewOverwrites << ',' << p.poolAvailable
                   << ',' << p.lastProcessingUs << '\n';
            if (warm)
            {
                if (!r.painted)
                {
                    app.exit(7);
                    return;
                }
                continue;
            }
            if (r.lostSamples || r.sampleVec.empty())
            {
                app.exit(5);
                return;
            }
            for (const auto& sample : r.sampleVec)
            {
                samples << i + 1 << ',' << sample.finishedNs << ',' << sample.latencyNs << ',' << sample.drawNs << '\n';
            }
        }
        if (now - start >= 20'000'000'000LL)
        {
            TracyMessageL("Measurement end");
            timer.stop();
            app.exit(window.grab().save("preview.png") ? 0 : 6);
        }
    });
    timer.start(5000);
    return app.exec();
}
