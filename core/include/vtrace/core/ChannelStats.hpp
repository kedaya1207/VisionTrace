#pragma once
#include <cstdint>
#include <atomic>
#include <cstddef>

namespace vtrace::core
{
struct ChannelStatsSnapshot
{
    std::uint64_t captured = 0;
    std::uint64_t previewOverwrites = 0;
    std::uint64_t skippedPeriods = 0;
    std::size_t poolAvailable = 0;
    std::size_t poolCapacity = 0;
    uint64_t captureAttemptCount;// 采集尝试总数
    uint64_t poolDropCount;// 池耗尽丢帧数
    uint64_t queueDropCount;// 队列满丢帧数
    uint64_t lastProcessingUs;// 最近一次处理耗时
};

class ChannelStats
{
public:
    ChannelStatsSnapshot GetSnapshot() const
    {
        ChannelStatsSnapshot snapshot;
        snapshot.captureAttemptCount = m_captureAttemptCount.load(std::memory_order::memory_order_relaxed);
        snapshot.poolDropCount = m_poolDropCount.load(std::memory_order::memory_order_relaxed);
        snapshot.queueDropCount = m_queueDropCount.load(std::memory_order::memory_order_relaxed);
        snapshot.lastProcessingUs = m_lastProcessingUs.load(std::memory_order::memory_order_relaxed);
        snapshot.captured = m_captured.load(std::memory_order_relaxed);
        snapshot.skippedPeriods = m_skippedPeriods.load(std::memory_order_relaxed);
        return snapshot;
    }

    void RecordCaptured() noexcept
    {
        m_captured.fetch_add(1, std::memory_order_relaxed);
    }

    void RecordCaptureAttempt(std::uint64_t skipped = 0)
    {
        if (skipped)
        {
            m_skippedPeriods.fetch_add(skipped, std::memory_order_relaxed);
        }
        m_captureAttemptCount.fetch_add(1, std::memory_order_relaxed);
    }

    void RecordPoolDrop()
    {
        m_poolDropCount.fetch_add(1, std::memory_order_relaxed);
    }

    void RecordQueueDrop()
    {
        m_queueDropCount.fetch_add(1, std::memory_order_relaxed);
    }

    void SetLastProcessingUs(uint64_t time)
    {
        m_lastProcessingUs.store(time, std::memory_order_relaxed);
    }

private:
    std::atomic_uint64_t m_captured{0};
    std::atomic_uint64_t m_skippedPeriods{0};
    std::atomic_uint64_t m_captureAttemptCount = 0;// 采集尝试总数
    std::atomic_uint64_t m_poolDropCount = 0;// 池耗尽丢帧数
    std::atomic_uint64_t m_queueDropCount = 0;// 队列满丢帧数
    std::atomic_uint64_t m_lastProcessingUs = 0;// 最近一次处理耗时
};

} // namespace vtrace::core
