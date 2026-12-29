#pragma once
#include <brasa_stacktrace/resolver.hpp>
#include <brasa_core/memory.hpp>

#include <vector>
#include <string_view>
#include <chrono>
#include <thread>
#include <source_location>
#include <format>
#include <optional>
#include <utility>

namespace brasa::log {
    enum class LogLevel {
        Trace = 0,
        Info,
        Warning,
        Error
    };

    struct LogCategory {
        std::string_view name;

        bool operator==(const LogCategory& log_category) const {
            return log_category.name == name;
        };
    };

    inline constexpr LogCategory UndefinedCategory{"Undefined"};

    struct LogDesc {
        enum class PrimaryLocation {
            CppCall,
            TraceTop
        };

        PrimaryLocation primary_location = PrimaryLocation::CppCall;
    };

    struct LogRecord {
        std::string message;
        LogLevel level = LogLevel::Trace;
        LogCategory category = UndefinedCategory;
        std::optional<std::source_location> cpp_call_location = std::nullopt;
        std::optional<stacktrace::StackTrace> trace = std::nullopt;
        LogDesc desc {};
        std::chrono::system_clock::time_point timestamp {};
        std::thread::id thread_id {};
    };

    class ILogSink {
    public:
        virtual ~ILogSink() = default;
        virtual void write(const LogRecord& record) = 0;
    };

    class Logger {
    public:
        std::vector<memory::Box<ILogSink>> sinks;

        void log(std::string_view message, std::source_location loc = std::source_location::current()) const {
            log_internal(loc, LogLevel::Info, UndefinedCategory, std::string{message});
        }

        void log(LogLevel level, std::string_view message, std::source_location loc = std::source_location::current()) const {
            log_internal(loc, level, UndefinedCategory, std::string{message});
        }

        template<typename... Args>
        void log(LogLevel level, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(std::nullopt, level, UndefinedCategory, std::format(fmt, std::forward<Args>(args)...));
        }

        template<typename... Args>
        void log(std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(std::nullopt, LogLevel::Info, UndefinedCategory, std::format(fmt, std::forward<Args>(args)...));
        }

        void log(std::source_location loc, LogLevel level, std::string_view message) const {
            log_internal(loc, level, UndefinedCategory, std::string{message});
        }

        void log(std::source_location loc, LogLevel level, LogCategory category, std::string_view message) const {
            log_internal(loc, level, category, std::string{message});
        }

        template<typename... Args>
        void log(std::source_location loc, LogLevel level, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(loc, level, UndefinedCategory, std::format(fmt, std::forward<Args>(args)...));
        }

        template<typename... Args>
        void log(std::source_location loc, LogLevel level, LogCategory category, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(loc, level, category, std::format(fmt, std::forward<Args>(args)...));
        }

        void log(std::source_location loc, stacktrace::StackTrace trace, LogDesc desc, LogLevel level, std::string_view message) const {
            log_internal(loc, level, UndefinedCategory, std::string{message}, std::move(trace), desc);
        }

        void log(std::source_location loc, stacktrace::StackTrace trace, LogDesc desc, LogLevel level, LogCategory category, std::string_view message) const {
            log_internal(loc, level, category, std::string{message}, std::move(trace), desc);
        }

        template<typename... Args>
        void log(std::source_location loc, stacktrace::StackTrace trace, LogDesc desc, LogLevel level, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(loc, level, UndefinedCategory, std::format(fmt, std::forward<Args>(args)...), std::move(trace), desc);
        }

        template<typename... Args>
        void log(std::source_location loc, stacktrace::StackTrace trace, LogDesc desc, LogLevel level, LogCategory category, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(loc, level, category, std::format(fmt, std::forward<Args>(args)...), std::move(trace), desc);
        }

        /// Defines whether to suppress all subsequent log reports on all sinks
        void set_suppressed(bool suppressed);

    private:
        void log_internal(
            std::optional<std::source_location> loc,
            LogLevel level,
            LogCategory category,
            std::string message,
            std::optional<stacktrace::StackTrace> trace = {},
            LogDesc desc = {}
        ) const;

        bool m_suppress_logging = false;
    };
}
