#pragma once
#include "vtrace/core/RenderPacket.hpp"
#include <mutex>
#include <utility>
#include <memory>

namespace vtrace::core
{
class DisplaySlot
{
public:
    void Publish(RenderPacket&& renderPacket)
    {
        auto nextPacket = std::make_shared<const RenderPacket>(std::move(renderPacket));
        std::lock_guard<std::mutex> lock(m_mutex);
        m_renderPacket.swap(nextPacket);
    }

    std::shared_ptr<const RenderPacket> LoadLatest()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_renderPacket;
    }

    void Clear()
    {
        std::shared_ptr<const RenderPacket> nptr = nullptr;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_renderPacket.swap(nptr);
    }

private:
    std::shared_ptr<const RenderPacket> m_renderPacket;
    std::mutex m_mutex;
};
}// namespace core