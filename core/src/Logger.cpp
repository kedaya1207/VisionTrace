#include "vtrace/core/Logger.hpp"

#include <algorithm>
#include <memory>
#include <utility>

#include <spdlog/async.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

namespace vtrace::core
{
Logger::Logger(const spdlog::filename_t& filePath, spdlog::level::level_enum consoleLevel, spdlog::level::level_enum fileLevel)
{
    auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    auto fileSink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(filePath);
    consoleSink->set_level(consoleLevel);
    fileSink->set_level(fileLevel);

    spdlog::init_thread_pool(8192, 1);
    const spdlog::sinks_init_list sinkList{consoleSink, fileSink};
    auto logger = std::make_shared<spdlog::async_logger>("vtrace", sinkList, spdlog::thread_pool());
    logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%n] [%^%l%$] %v");
    logger->set_level(std::min(consoleLevel, fileLevel));
    logger->flush_on(spdlog::level::info);
    spdlog::set_default_logger(std::move(logger));
}

Logger::~Logger()
{
    spdlog::shutdown();
}
}  // 命名空间 vtrace::core
