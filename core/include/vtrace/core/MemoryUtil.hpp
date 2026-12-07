#pragma once
#include <limits>
#include <cstdlib>

namespace MemoryUtil
{
    inline bool AlignUp(std::size_t& size, std::size_t alignment)
    {
        if (size == 0 || alignment == 0 || (alignment & (alignment - 1)) != 0)
        {
            return false;
        }

        const auto mask = alignment - 1;
        if (size > (std::numeric_limits<std::size_t>::max)() - mask)
        {
            return false;
        }

        size = (size + mask) & ~mask;
        return true;
    }

    inline void* AlignedAlloc(size_t size, size_t alignment)
    {
        if (size <= 0 || alignment <= 0 || (alignment & (alignment - 1)) != 0)
        {
            return nullptr;
        }
#ifdef _WIN32
        void* ptr = _aligned_malloc(size,  alignment);
        if (ptr == nullptr ||  ((unsigned long long)ptr % alignment ) != 0)
        {
            return nullptr;
        }
        return ptr;
#elif defined(__linux__)
        const auto requestedAlignment = static_cast<std::size_t>(alignment);
        // POSIX 要求对齐值是指针大小的整数倍。
        const auto allocationAlignment = requestedAlignment < sizeof(void*) ? sizeof(void*) : requestedAlignment;
        void* ptr = nullptr;
        if (::posix_memalign(&ptr, allocationAlignment, static_cast<std::size_t>(size)) != 0)
        {
            return nullptr;
        }
        return ptr;
#else
        return nullptr;
#endif
    }

    inline void AlignedFree(void* ptr)
    {
#ifdef _WIN32
        if (ptr == nullptr)
        {
            return;
        }
        _aligned_free(ptr);
#elif defined(__linux__)
        std::free(ptr);
#endif
    }
}