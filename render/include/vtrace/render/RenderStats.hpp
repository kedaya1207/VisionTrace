#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace vtrace::render
{
struct PaintSample
{
    std::int64_t finishedNs;
    std::int64_t latencyNs;
    std::int64_t drawNs;
};

struct RenderSnapshot
{
    std::uint64_t submitted = 0;
    std::uint64_t painted = 0;
    std::int64_t conversionNs = 0;
    std::vector<PaintSample> sampleVec;
    std::uint64_t lostSamples = 0;
};

// GUI thread only. No allocation or sorting on the render path.
class RenderStats
{
public:
    void Submit(std::int64_t timestamp, std::int64_t conversionNs) noexcept
    {
        ++m_submitted;
        m_conversionNs += conversionNs;
        m_timestamp = timestamp;
        m_pending = true;
    }

    void Clear() noexcept { m_pending = false; }

    void Paint(std::int64_t startNs, std::int64_t endNs) noexcept
    {
        if (!m_pending)
        {
            return;
        }
        m_pending = false;
        const auto latency = m_timestamp > 0 && m_timestamp <= endNs ? endNs - m_timestamp : -1;
        m_sampleArray[m_painted % m_sampleArray.size()] = {endNs, latency, endNs - startNs};
        ++m_painted;
    }

    [[nodiscard]] RenderSnapshot ReadSince(std::uint64_t cursor) const
    {
        RenderSnapshot result;
        result.submitted = m_submitted;
        result.painted = m_painted;
        result.conversionNs = m_conversionNs;
        const auto pending = cursor <= m_painted ? m_painted - cursor : m_painted;
        const auto count = (std::min<std::uint64_t>)(pending, m_sampleArray.size());
        result.lostSamples = pending - count;
        result.sampleVec.reserve(static_cast<std::size_t>(count));
        for (auto i = m_painted - count; i < m_painted; ++i)
        {
            result.sampleVec.push_back(m_sampleArray[i % m_sampleArray.size()]);
        }
        return result;
    }

private:
    std::array<PaintSample, 256> m_sampleArray{};
    std::uint64_t m_submitted = 0;
    std::uint64_t m_painted = 0;
    std::int64_t m_timestamp = 0;
    std::int64_t m_conversionNs = 0;
    bool m_pending = false;
};

struct LatencyPercentiles
{
    double p50 = 0;
    double p95 = 0;
    double p99 = 0;
};

// Nearest rank, in milliseconds. Ignore frames without a source timestamp.
inline LatencyPercentiles MeasureLatency(const std::vector<PaintSample>& sampleVec)
{
    std::vector<std::int64_t> latencyVec;
    latencyVec.reserve(sampleVec.size());
    for (const auto& sample : sampleVec)
    {
        if (sample.latencyNs >= 0)
        {
            latencyVec.push_back(sample.latencyNs);
        }
    }
    if (latencyVec.empty())
    {
        return {};
    }
    std::sort(latencyVec.begin(), latencyVec.end());
    const auto rank = [&](std::size_t percent)
    {
        return static_cast<double>(latencyVec[(percent * latencyVec.size() - 1) / 100]) / 1e6;
    };
    return {rank(50), rank(95), rank(99)};
}
} // namespace vtrace::render
