#include "logger.hpp"
#include <brasa_core/optional.hpp>
#include <brasa_core/string.hpp>
#include <brasa_log/sinks/console_sink.hpp>

#include <memory>
#include <mutex>
#include <chrono>

namespace brasa::log {
    namespace {
        std::mutex log_mutex;
    }

    Logger& global_logger() {
        static Logger logger = [] {
            Logger l;
            l.sinks.push_back(std::make_unique<ConsoleLogSink>());
            return l;
        }();
        return logger;
    }

    void Logger::log_internal(
        Optional<std::source_location> loc,
        LogLevel level,
        LogCategory category,
        String message,
        Optional<stacktrace::StackTrace> trace,
        LogDesc desc
    ) const {
        if (m_suppress_logging)
            return;

        std::lock_guard lock(log_mutex);

        const LogRecord instant {
            .message = std::move(message),
            .level = level,
            .category = category,
            .cpp_call_location = loc,
            .trace = std::move(trace),
            .desc = desc,
            .timestamp = std::chrono::system_clock::now(),
            .thread_id = std::this_thread::get_id(),
        };

        for (const auto& sink : sinks)
            sink->write(instant);
    }

    void Logger::set_suppressed(bool supress) {
        std::lock_guard lock(log_mutex);
        m_suppress_logging = supress;
    }
}
