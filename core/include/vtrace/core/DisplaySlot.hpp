#pragma once
#include "vtrace/core/RenderPacket.hpp"
#include <mutex>
#include <utility>
#include <memory>
#include <cstdint>

namespace vtrace::core
{
class DisplaySlot
{
public:
    void Publish(RenderPacket&& renderPacket)
    {
        auto nextPacket = std::make_shared<const RenderPacket>(std::move(renderPacket));
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_unread)
        {
            ++m_overwrites;
        }
        m_unread = true;
        m_renderPacket.swap(nextPacket);
    }

    std::shared_ptr<const RenderPacket> LoadLatest()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_unread = false;
        return m_renderPacket;
    }

    std::uint64_t Overwrites() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_overwrites;
    }

    void Clear()
    {
        std::shared_ptr<const RenderPacket> nptr = nullptr;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_unread = false;
        m_renderPacket.swap(nptr);
    }

private:
    std::shared_ptr<const RenderPacket> m_renderPacket;
    mutable std::mutex m_mutex;
    std::uint64_t m_overwrites = 0;
    bool m_unread = false;
};
}// namespace core