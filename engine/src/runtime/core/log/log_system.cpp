#include "runtime/core/log/log_system.h"

#include <spdlog/async.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

namespace Coconut {
    LogSystem::LogSystem()
    {
#ifdef NDEBUG
        // Release: 不需要控制台输出, 也不希望产生日志开销。
        // 使用 null sink + level off, 调用仍然安全, 但不会格式化/输出任何内容。
        m_logger = std::make_shared<spdlog::logger>(
            "coconut_logger", std::make_shared<spdlog::sinks::null_sink_mt>());
        m_logger->set_level(spdlog::level::off);
        spdlog::register_logger(m_logger);
#else
        auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
        console_sink->set_level(spdlog::level::trace);
        console_sink->set_pattern("[%^%l%$] %v");

        const spdlog::sinks_init_list sink_list = {console_sink};

        spdlog::init_thread_pool(8192, 1);

        m_logger = std::make_shared<spdlog::async_logger>("coconut_logger",
                                                          sink_list.begin(),
                                                          sink_list.end(),
                                                          spdlog::thread_pool(),
                                                          spdlog::async_overflow_policy::block);
        m_logger->set_level(spdlog::level::trace);

        spdlog::register_logger(m_logger);
#endif
    }

    LogSystem::~LogSystem()
    {
        if (m_logger) {
            m_logger->flush();
        }
        spdlog::drop_all();
    }
}
