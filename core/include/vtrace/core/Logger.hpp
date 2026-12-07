#pragma once

#include <spdlog/common.h>

namespace vtrace::core
{
class Logger
{
public:
    // 在应用启动时创建一次，在日志生产线程退出后销毁。
    explicit Logger(const spdlog::filename_t& filePath, spdlog::level::level_enum consoleLevel = spdlog::level::info, spdlog::level::level_enum fileLevel = spdlog::level::debug);
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
};
}  // 命名空间 vtrace::core
