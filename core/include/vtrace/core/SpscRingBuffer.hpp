#pragma once
#include <vector>
#include <optional>
#include <atomic>
#include <type_traits>

namespace vtrace::core
{
template <typename T>
class SpscRingBuffer
{
    static_assert(std::is_nothrow_move_constructible_v<T>, "T must be nothrow move constructible");
    static_assert(std::is_nothrow_destructible_v<T>, "T must be nothrow destructible");

public:
    explicit SpscRingBuffer(size_t capacity)
    {
        if (capacity < 2 || (capacity & (capacity - 1)) != 0)// capacity必须是2的幂次
        {
            throw std::invalid_argument("capacity must be a nonzero power of two");
        }
        m_capacity = capacity;
        m_mask = m_capacity - 1;
        m_ringbuffer.resize(m_capacity);
    }

    bool TryPush(T&& value)
    {
        size_t readIndex = m_readIndex.load(std::memory_order::memory_order_acquire);
        size_t writeIndex = m_writeIndex.load(std::memory_order::memory_order_relaxed);
        if (writeIndex - readIndex == m_capacity)// 队列已满，丢弃这一帧
        {
            return false;
        }
        auto index = writeIndex & m_mask;
        m_ringbuffer[index].emplace(std::move(value));
        m_writeIndex.store(writeIndex + 1, std::memory_order::memory_order_release);
        return true;
    }

    std::optional<T> TryPop() noexcept
    {
        size_t readIndex = m_readIndex.load(std::memory_order::memory_order_relaxed);
        size_t writeIndex = m_writeIndex.load(std::memory_order::memory_order_acquire);
        if (readIndex == writeIndex)// 队列为空
        {
            return std::nullopt;
        }
        auto index = readIndex & m_mask;
        auto result = std::move(m_ringbuffer[index]);
        m_ringbuffer[index].reset();
        m_readIndex.store(readIndex + 1, std::memory_order::memory_order_release);
        return result;
    }

    // 返回队列当前元素数量的近似快照。
    // 并发运行期间不保证精确性。
    // 生产者和消费者停止后，返回精确值。
    size_t Size() const
    {
        auto readIndex = m_readIndex.load(std::memory_order::memory_order_acquire);
        auto writeIndex = m_writeIndex.load(std::memory_order::memory_order_acquire);
        return std::min(writeIndex - readIndex, m_capacity);
    }

    std::size_t Capacity() const noexcept
    {
        return m_capacity;
    }

    // 调用前置条件：
    // 1. 生产者和消费者线程均已停止并完成 join。
    // 2. 不允许其他线程并发访问队列。
    // 3. 不允许与 TryPush、TryPop、Clear 并发执行。
    //
    // 此函数不释放队列预分配的存储空间。
    void Clear()
    {
        for (auto& slot : m_ringbuffer)
        {
            slot.reset();
        }
        m_readIndex.store(0, std::memory_order::memory_order_relaxed);
        m_writeIndex.store(0, std::memory_order::memory_order_relaxed);
    }

private:
    size_t m_capacity;
    size_t m_mask;
    std::vector<std::optional<T>> m_ringbuffer;
    alignas(64) std::atomic<size_t> m_readIndex = 0;
    alignas(64) std::atomic<size_t> m_writeIndex = 0;
};
}// namespace core