#include "vtrace/core/CoreSmoke.hpp"

#include <mutex>

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#include <tracy/Tracy.hpp>

namespace vtrace
{
namespace
{
std::once_flag g_loggingInitFlag;
}  // namespace

void InitLogging()
{
    std::call_once(g_loggingInitFlag, []() {
        auto consoleLogger = spdlog::stdout_color_mt("vtrace");
        consoleLogger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%n] [%^%l%$] %v");
        consoleLogger->set_level(spdlog::level::info);
        spdlog::set_default_logger(consoleLogger);
        spdlog::flush_on(spdlog::level::info);
    });
}

int RunCoreSmoke(int value)
{
    ZoneScoped;
    spdlog::info("VisionTrace core smoke executed (input={})", value);
    return value + 1;
}

}  // namespace vtrace
