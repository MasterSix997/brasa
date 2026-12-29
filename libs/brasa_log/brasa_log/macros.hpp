#pragma once

#include <brasa_log/logger.hpp>
#include <brasa_stacktrace/resolver.hpp>

#include <source_location>

namespace brasa::log {
    Logger& global_logger();
}

#define LOG_LEVEL_TRACE   0
#define LOG_LEVEL_INFO    1
#define LOG_LEVEL_WARNING 2
#define LOG_LEVEL_ERROR   3
#define LOG_LEVEL_OFF     4

#ifndef ENGINE_LOG_LEVEL
#define ENGINE_LOG_LEVEL LOG_LEVEL_TRACE
#endif

#define LOG_CATEGORY(name) \
    inline constexpr ::brasa::log::LogCategory name{#name}

#if ENGINE_LOG_LEVEL <= LOG_LEVEL_TRACE

#define LOG_TRACE(...) \
    do { \
        ::brasa::log::global_logger().log( \
            std::source_location::current(), \
            ::brasa::log::LogLevel::Trace, \
            __VA_ARGS__ \
        ); \
    } while (false)

#else

#define LOG_TRACE(...) \
    do { \
    } while (false)

#endif

#if ENGINE_LOG_LEVEL <= LOG_LEVEL_INFO

#define LOG_INFO(...) \
    do { \
        ::brasa::log::global_logger().log( \
            std::source_location::current(), \
            ::brasa::log::LogLevel::Info, \
            __VA_ARGS__ \
        ); \
    } while (false)

#else

#define LOG_INFO(...) \
    do { \
    } while (false)

#endif

#if ENGINE_LOG_LEVEL <= LOG_LEVEL_WARNING

#define LOG_WARNING(...) \
    do { \
        ::brasa::log::global_logger().log( \
            std::source_location::current(), \
            ::brasa::stacktrace::capture_trace(0), \
            ::brasa::log::LogDesc{ \
                ::brasa::log::LogDesc::PrimaryLocation::TraceTop \
            }, \
            ::brasa::log::LogLevel::Warning, \
            __VA_ARGS__ \
        ); \
    } while (false)

#else

#define LOG_WARNING(...) \
    do { \
    } while (false)

#endif

#if ENGINE_LOG_LEVEL <= LOG_LEVEL_ERROR

#define LOG_ERROR(...) \
    do { \
        ::brasa::log::global_logger().log( \
            std::source_location::current(), \
            ::brasa::stacktrace::capture_trace(0), \
            ::brasa::log::LogDesc{ \
                ::brasa::log::LogDesc::PrimaryLocation::TraceTop \
            }, \
            ::brasa::log::LogLevel::Error, \
            __VA_ARGS__ \
        ); \
    } while (false)

#else

#define LOG_ERROR(...) \
    do { \
    } while (false)

#endif

#define LOG(level, ...) \
    do { \
        const auto logLevel = (level); \
        switch (logLevel) { \
            case ::brasa::log::LogLevel::Trace: \
                LOG_TRACE(__VA_ARGS__); \
                break; \
            case ::brasa::log::LogLevel::Info: \
                LOG_INFO(__VA_ARGS__); \
                break; \
            case ::brasa::log::LogLevel::Warning: \
                LOG_WARNING(__VA_ARGS__); \
                break; \
            case ::brasa::log::LogLevel::Error: \
                LOG_ERROR(__VA_ARGS__); \
                break; \
        } \
    } while (false)

#define LOG_SET_SUPPRESSED(suppressed) \
    do { \
        ::brasa::log::global_logger().set_suppressed(suppressed); \
    } while (false)
