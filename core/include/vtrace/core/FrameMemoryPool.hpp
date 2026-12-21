#pragma once
#include <memory>
#include <vector>
#include <mutex>
#include "vtrace/core/MemoryUtil.hpp"
#include <atomic>

namespace vtrace::core
{
struct AlignedDeleter
{
    void operator()(void* p) const noexcept
    {
        MemoryUtil::AlignedFree(p);
    }
};

using AlignedBlock = std::unique_ptr<uint8_t, AlignedDeleter>;

class FrameMemoryPool : public std::enable_shared_from_this<FrameMemoryPool>
{
public:
    // 禁用拷贝构造与拷贝赋值
    FrameMemoryPool(const FrameMemoryPool&) = delete;
    FrameMemoryPool& operator=(const FrameMemoryPool&) = delete;

    // 禁用移动构造与移动赋值
    FrameMemoryPool(FrameMemoryPool&&) = delete;
    FrameMemoryPool& operator=(FrameMemoryPool&&) = delete;

    ~FrameMemoryPool();

public:
    static std::shared_ptr<FrameMemoryPool> Create(size_t blockSize, int blockCount, int alignment = 64);
    std::shared_ptr<uint8_t> AcquireBlock();
    size_t BlockSize() const noexcept;
    std::size_t AvailableBlocks() const;


private:
    FrameMemoryPool() = default;
    FrameMemoryPool(size_t blockSize, int blockCount, int alignment = 64);
    void ReleaseBlock(uint8_t* ptr);

private:
    size_t m_blockSize;
    int m_capacity;
    int m_alignment;
    std::vector<AlignedBlock> m_freeBlockVec;
    mutable std::mutex m_blockMutex;
    std::atomic_int m_poolExhaustionCount = 0;
};
}// namespace core