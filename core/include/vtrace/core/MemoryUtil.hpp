#pragma once
#include <limits>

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

    inline void AlignedAlloc(/*int size, int alignment*/)
    {

    }

    inline void AlignedFree(/*void* ptr*/)
    {

    }
}