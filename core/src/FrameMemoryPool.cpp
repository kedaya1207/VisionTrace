#include "vtrace/core/FrameMemoryPool.hpp"

namespace vtrace::core
{
std::shared_ptr<FrameMemoryPool> FrameMemoryPool::Create(size_t blockSize, int blockCount, int alignment)
{
    if (blockSize <= 0 || blockCount <= 0 || alignment <= 0)
    {
        return nullptr;
    }
    bool res = MemoryUtil::AlignUp(blockSize, alignment);
    if (res == false)
    {
        return nullptr;
    }
    auto poolPtr =  std::shared_ptr<FrameMemoryPool>(new FrameMemoryPool(blockSize, blockCount, alignment));
    poolPtr->m_freeBlockVec.reserve(blockCount);
    for (size_t i = 0; i < blockCount; ++i)
    {
        auto* ptr = static_cast<uint8_t*>(MemoryUtil::AlignedAlloc(blockSize, alignment));
        AlignedBlock block(ptr);
        if (block == nullptr)
        {
            return nullptr;
        }
        poolPtr->m_freeBlockVec.push_back(std::move(block));
    }
    return poolPtr;
}

std::shared_ptr<uint8_t> FrameMemoryPool::AcquireBlock()
{
    std::unique_lock<std::mutex> lock(m_blockMutex);
    if (m_freeBlockVec.empty())
    {
        m_poolExhaustionCount += 1;
        return nullptr;
    }
    auto blockRawPtr = m_freeBlockVec.back().release();
    m_freeBlockVec.pop_back();
    lock.unlock();
    auto weakPoolPtr = this->weak_from_this();
    std::shared_ptr<uint8_t> blockPtr(blockRawPtr, [weakPoolPtr](uint8_t* ptr){
        if (ptr == nullptr)
        {
            return;
        }
        if (auto pool = weakPoolPtr.lock())// 池还在就归还
        {
            pool->ReleaseBlock(ptr);
        }
        else// 池不在就销毁
        {
            MemoryUtil::AlignedFree(ptr);
        }
    });
    return blockPtr;
}

std::size_t FrameMemoryPool::AvailableBlocks() const
{
    std::lock_guard<std::mutex> lock(m_blockMutex);
    return m_freeBlockVec.size();
}

size_t FrameMemoryPool::BlockSize() const noexcept
{
    return m_blockSize;
}

FrameMemoryPool::~FrameMemoryPool()
{

}

FrameMemoryPool::FrameMemoryPool(size_t blockSize, int blockCount, int alignment)
    : m_blockSize(blockSize)
    , m_capacity(blockCount)
    , m_alignment(alignment)
{

}

void FrameMemoryPool::ReleaseBlock(uint8_t* ptr)
{
    std::lock_guard<std::mutex> lock(m_blockMutex);
    m_freeBlockVec.emplace_back(ptr);
}
}// namespace core