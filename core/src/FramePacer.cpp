#include "vtrace/core/FramePacer.hpp"
#include <cstdio>
#include <immintrin.h>
#include <system_error>
#include <stdexcept>
#include <string>

namespace
{
[[noreturn]] void ThrowWin32Error(const char* operation)
{
    const auto error = static_cast<int>(GetLastError());
    throw std::system_error(error, std::system_category(), std::string(operation) + " (Win32 " + std::to_string(error) + ")");
}
}

using namespace std::chrono_literals;
constexpr auto g_spinWindow = 1ms;// 自旋周期1ms，这里的单位是纳秒

vtrace::core::FramePacer::FramePacer(int fps)
{
    m_timerHandle.reset(CreateWaitableTimerExW(
        nullptr, nullptr, 
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE));
    if (m_timerHandle == nullptr)
    {
        ThrowWin32Error("CreateWaitableTimerExW failed");
    }
    m_stopEvent.reset(CreateEventW(
        nullptr,  // 默认安全属性
        TRUE,     // bManualReset = TRUE（手动重置）
        FALSE,    // bInitialState = FALSE（初始无信号）
        nullptr   // 匿名事件（仅本进程内使用，避免全局重名）
    ));
    if (m_stopEvent == nullptr)
    {
        ThrowWin32Error("CreateEventW failed");
    } 
    if (fps <= 0)
    {
        throw std::invalid_argument("Invalid Fps");
    }
    m_interval = std::chrono::nanoseconds(1'000'000'000LL / fps);
    m_deadline = std::chrono::steady_clock::now();
}

std::optional<vtrace::core::FramePacer::TickResult> vtrace::core::FramePacer::WaitNext() 
{
    if (m_isStop.load(std::memory_order_relaxed))
    {
        return std::nullopt;
    }
    TickResult tickResult;
    auto now = std::chrono::steady_clock::now();
    m_deadline += m_interval;
    if (now >= m_deadline)
    {
        tickResult.skippedPeriods = (now - m_deadline) / m_interval + 1;
        m_deadline += tickResult.skippedPeriods * m_interval;
    }
    const auto waitTime = m_deadline - std::chrono::steady_clock::now() - g_spinWindow;
    LARGE_INTEGER dueTime{};
    const auto waitNs = std::chrono::duration_cast<std::chrono::nanoseconds>(waitTime).count();
    if (waitNs >= 100)
    {
        dueTime.QuadPart = -(waitNs / 100);
        if (SetWaitableTimer(m_timerHandle.get(), &dueTime, 0, nullptr, nullptr, FALSE) == 0)
        {
            ThrowWin32Error("SetWaitableTimer failed");
        }
        HANDLE handles[2] = { m_stopEvent.get(), m_timerHandle.get() };// m_stopEvent放第0个
        const DWORD result = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
        if (result == WAIT_OBJECT_0)// 下标0触发，收到中断请求
        {
            return std::nullopt;
        }
        else if (result == WAIT_FAILED)
        {
            ThrowWin32Error("WaitForMultipleObjects failed");
        }
        else if (result != WAIT_OBJECT_0 + 1)
        {
            throw std::runtime_error("Unexpected timer wait result");
        }
    }
    while (std::chrono::steady_clock::now() < m_deadline)
    {
        if (m_isStop.load(std::memory_order_relaxed))
        {
            return std::nullopt;
        }
        _mm_pause();
    }
    const auto lateness = std::chrono::steady_clock::now() - m_deadline;
    tickResult.latenessNs = std::chrono::duration_cast<std::chrono::nanoseconds>(lateness).count();
    return tickResult;
}

void vtrace::core::FramePacer::Interrupt() noexcept
{
    m_isStop.store(true, std::memory_order_relaxed);
    if (!::SetEvent(m_stopEvent.get()))
    {
        const DWORD error = ::GetLastError();
        std::fprintf(stderr, "FramePacer: SetEvent failed (Win32 %lu)\n", error);
    }
}
