#pragma once

#include <cstdint>

namespace vtrace::core
{
class Clock
{
public:
    static std::int64_t NowNs() noexcept;
};
}  // 命名空间 vtrace::core
