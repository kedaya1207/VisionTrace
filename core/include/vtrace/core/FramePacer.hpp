#pragma once
#include <Windows.h>
#include <chrono>
#include <optional>
#include <cstdint>
#include <atomic>
#include <memory>

namespace vtrace::core
{
struct HandleCloser
{
    void operator()(HANDLE handle) const noexcept
    {
        ::CloseHandle(handle);
    }
};
using UniqueHandle = std::unique_ptr<void, HandleCloser>;

class FramePacer
{
public:
    struct TickResult
    {
        std::uint64_t skippedPeriods = 0;// 本次跳过的理论采集周期数
        std::int64_t latenessNs = 0;// 	实际唤醒时间相对于目标截止时间的迟到量
    };

    explicit FramePacer(int fps);
    ~FramePacer() = default;

    [[nodiscard]] std::optional<TickResult> WaitNext();
    void Interrupt() noexcept;

    FramePacer(const FramePacer&) = delete;
    FramePacer& operator=(const FramePacer&) = delete;
    FramePacer(FramePacer&&) = delete;
    FramePacer& operator=(FramePacer&&) = delete;

private:
    UniqueHandle m_timerHandle;
    UniqueHandle m_stopEvent;
    std::chrono::nanoseconds m_interval;
    std::chrono::steady_clock::time_point m_deadline;
    std::atomic_bool m_isStop = false;
};
} // namespace vtrace::core
