#pragma once
#include <brasa_core/optional.hpp>
#include <brasa_core/std_format.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_stacktrace/resolver.hpp>

#include <memory>
#include <vector>
#include <chrono>
#include <thread>
#include <source_location>
#include <format>
#include <utility>

namespace brasa::log {
    enum class LogLevel {
        Trace = 0,
        Info,
        Warning,
        Error
    };

    /// @brief Names the part of the program that a message comes from.
    ///
    /// Categories with the same name are equal.
    /// The text of `name` is not copied, not even by `LogRecord::copy()`.
    /// It must stay valid while a record uses it, as the text of a string literal does.
    struct LogCategory {
        StringView name;

        bool operator==(const LogCategory& log_category) const {
            return log_category.name == name;
        };
    };

    /// @brief Category of a message logged without one.
    inline constexpr LogCategory UndefinedCategory{"Undefined"};

    /// @brief Tells the sinks how to show a message.
    struct LogDesc {
        /// @brief Selects the location that a sink shows first.
        enum class PrimaryLocation {
            /// @brief The location in `LogRecord::cpp_call_location`.
            CppCall,
            /// @brief The newest frame of `LogRecord::trace`.
            ///
            /// If there is no trace, `ConsoleLogSink` uses `LogRecord::cpp_call_location`.
            TraceTop
        };

        PrimaryLocation primary_location = PrimaryLocation::CppCall;
    };

    /// @brief Holds a message and the information that the sinks receive with it.
    ///
    /// `cpp_call_location` and `trace` are empty if they were not passed to `Logger::log()`.
    ///
    /// Copies are explicit, through `copy()`.
    struct LogRecord {
        String message;
        LogLevel level = LogLevel::Trace;
        LogCategory category = UndefinedCategory;
        Optional<std::source_location> cpp_call_location = none;
        Optional<stacktrace::StackTrace> trace = none;
        LogDesc desc {};
        std::chrono::system_clock::time_point timestamp {};
        std::thread::id thread_id {};

        [[nodiscard]] LogRecord copy() const {
            return {
                .message = message.copy(),
                .level = level,
                .category = category,
                .cpp_call_location = cpp_call_location,
                .trace = trace.copy(),
                .desc = desc,
                .timestamp = timestamp,
                .thread_id = thread_id,
            };
        }
    };

    /// @brief Receives the messages of a `Logger`, for example to write them to a file.
    class ILogSink {
    public:
        virtual ~ILogSink() = default;

        /// @brief Writes a message.
        ///
        /// @param record The message, valid only during the call. To keep it, store a `record.copy()`.
        /// @note Thread safety: called on the thread that logged the message, and never by two threads at the same time.
        /// @warning Do not log or call `Logger::set_suppressed()` from this function.
        /// All loggers share a lock that is held during the call, so the thread would deadlock.
        virtual void write(const LogRecord& record) = 0;
    };

    /// @brief Sends each message to all of its sinks.
    ///
    /// `log()` calls the sinks before it returns, in the order in which they are in `sinks`.
    /// It receives a text or a format string with arguments. Without arguments, the message is not formatted, so `{}` is logged as it is.
    ///
    /// @note Thread safety: `log()` and `set_suppressed()` can be called from several threads at the same time.
    /// Changing `sinks` requires that no other thread is using the logger.
    class Logger {
    public:
        /// @brief The sinks that receive the messages.
        ///
        /// None of them can be null.
        std::vector<std::unique_ptr<ILogSink>> sinks;

        /// @brief Logs a text at `LogLevel::Info`, with the location of the call.
        void log(StringView message, std::source_location loc = std::source_location::current()) const {
            log_internal(loc, LogLevel::Info, UndefinedCategory, String(message));
        }

        /// @brief Logs a text with the location of the call.
        void log(LogLevel level, StringView message, std::source_location loc = std::source_location::current()) const {
            log_internal(loc, level, UndefinedCategory, String(message));
        }

        /// @brief Formats and logs a message, without a source location.
        ///
        /// To include the location, use an overload that receives a `source_location`.
        template<typename... Args>
        void log(LogLevel level, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(none, level, UndefinedCategory, format_text(fmt, std::forward<Args>(args)...));
        }

        /// @brief Formats and logs a message at `LogLevel::Info`, without a source location.
        ///
        /// To include the location, use an overload that receives a `source_location`.
        template<typename... Args>
        void log(std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(none, LogLevel::Info, UndefinedCategory, format_text(fmt, std::forward<Args>(args)...));
        }

        /// @brief Logs a text with a source location.
        void log(std::source_location loc, LogLevel level, StringView message) const {
            log_internal(loc, level, UndefinedCategory, String(message));
        }

        /// @brief Logs a text with a source location and a category.
        void log(std::source_location loc, LogLevel level, LogCategory category, StringView message) const {
            log_internal(loc, level, category, String(message));
        }

        /// @brief Formats and logs a message with a source location.
        template<typename... Args>
        void log(std::source_location loc, LogLevel level, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(loc, level, UndefinedCategory, format_text(fmt, std::forward<Args>(args)...));
        }

        /// @brief Formats and logs a message with a source location and a category.
        template<typename... Args>
        void log(std::source_location loc, LogLevel level, LogCategory category, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(loc, level, category, format_text(fmt, std::forward<Args>(args)...));
        }

        /// @brief Logs a text with a source location and a stack trace.
        void log(std::source_location loc, stacktrace::StackTrace trace, LogDesc desc, LogLevel level, StringView message) const {
            log_internal(loc, level, UndefinedCategory, String(message), std::move(trace), desc);
        }

        /// @brief Logs a text with a source location, a stack trace and a category.
        void log(std::source_location loc, stacktrace::StackTrace trace, LogDesc desc, LogLevel level, LogCategory category, StringView message) const {
            log_internal(loc, level, category, String(message), std::move(trace), desc);
        }

        /// @brief Formats and logs a message with a source location and a stack trace.
        template<typename... Args>
        void log(std::source_location loc, stacktrace::StackTrace trace, LogDesc desc, LogLevel level, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(loc, level, UndefinedCategory, format_text(fmt, std::forward<Args>(args)...), std::move(trace), desc);
        }

        /// @brief Formats and logs a message with a source location, a stack trace and a category.
        template<typename... Args>
        void log(std::source_location loc, stacktrace::StackTrace trace, LogDesc desc, LogLevel level, LogCategory category, std::format_string<Args...> fmt, Args&&... args) const {
            log_internal(loc, level, category, format_text(fmt, std::forward<Args>(args)...), std::move(trace), desc);
        }

        /// @brief Stops or resumes sending messages to the sinks.
        ///
        /// A message logged while the logger is suppressed is discarded, but its arguments are still formatted.
        /// If another thread is writing a message, waits until the sinks have received it.
        ///
        /// @param suppressed `true` to stop, or `false` to resume.
        void set_suppressed(bool suppressed);

    private:
        void log_internal(
            Optional<std::source_location> loc,
            LogLevel level,
            LogCategory category,
            String message,
            Optional<stacktrace::StackTrace> trace = {},
            LogDesc desc = {}
        ) const;

        bool m_suppress_logging = false;
    };
}
