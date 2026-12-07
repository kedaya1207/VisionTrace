#include "vtrace/core/Clock.hpp"

#include <chrono>

namespace vtrace::core
{
std::int64_t Clock::NowNs() noexcept
{
    const auto elapsed = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
}
}  // 命名空间 vtrace::core
