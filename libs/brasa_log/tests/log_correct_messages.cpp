#include <gtest/gtest.h>
#include <brasa_log/brasa_log.hpp>
#include <brasa_log/sinks/console_sink.hpp>
#include <brasa_log/sinks/stack_trace_format.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

using namespace brasa;

namespace {
    class CollectLogSink : public log::ILogSink {
    public:
        std::vector<log::LogRecord> logs;

        void write(const log::LogRecord& log) override {
            logs.push_back(log.copy());
        }
    };

    template<typename... Frames>
    stacktrace::StackTrace trace_of(Frames... frames) {
        stacktrace::StackTrace trace;
        (trace.add_frame(std::move(frames)), ...);
        return trace;
    }

    LOG_CATEGORY(Core);
    LOG_CATEGORY(Physics);
}

TEST(GlobalLogger, GlobalLoggerDefaultSinks_IsConsoleLogSink) {
    ASSERT_EQ(log::global_logger().sinks.size(), 1);
    EXPECT_EQ(static_cast<log::ConsoleLogSink*>(log::global_logger().sinks[0].get())->min_level, log::LogLevel::Trace);
}

TEST(ConsoleLogSink, DefaultOutput_IsCorrectlyInitialized) {
    log::ConsoleLogSink console_sink{};

    EXPECT_EQ(&console_sink.get_out_stream(), &std::cout);
    EXPECT_EQ(&console_sink.get_err_stream(), &std::cerr);
}

TEST(ConsoleLogSink, InitializeWithCustomStream_IsCorrectlyInitialized) {
    std::ostringstream out;
    std::ostringstream err;
    log::ConsoleLogSink console_sink{out, err};

    EXPECT_EQ(&console_sink.get_out_stream(), &out);
    EXPECT_EQ(&console_sink.get_err_stream(), &err);
}

TEST(ConsoleLogSink, SetCustomStream_IsCorrectlyOverrided) {
    std::ostringstream out;
    std::ostringstream err;
    log::ConsoleLogSink console_sink{};
    console_sink.set_out_stream(out);
    console_sink.set_err_stream(err);

    EXPECT_EQ(&console_sink.get_out_stream(), &out);
    EXPECT_EQ(&console_sink.get_err_stream(), &err);
}

TEST(ConsoleLogSink, DifferentLevels_GoToCorrectlyStream) {
    std::ostringstream out;
    std::ostringstream err;
    log::ConsoleLogSink console_sink{out, err};

    auto assert_stream = [&console_sink](log::LogLevel level, std::ostringstream& expected, std::ostringstream& other) {
        log::LogRecord log_record {
            .message = String("Message"),
            .level = level,
        };
        console_sink.write(log_record);

        EXPECT_FALSE(expected.str().empty());
        EXPECT_TRUE(other.str().empty());

        expected.str("");
        other.str("");
    };

    assert_stream(log::LogLevel::Trace, out, err);
    assert_stream(log::LogLevel::Info, out, err);
    assert_stream(log::LogLevel::Warning, err, out);
    assert_stream(log::LogLevel::Error, err, out);
    // assert_stream(static_cast<log::LogLevel>(55), err, out);
}

TEST(ConsoleLogSink, SimpleLog_CorrectlyFormattedLog) {
    std::ostringstream out;
    std::ostringstream err;
    log::ConsoleLogSink console_sink{out, err};
    console_sink.ansi_behavior = log::ConsoleLogSink::AnsiBehavior::ForceNotUse;

    log::LogRecord log_record {
        .message = String("Log Message"),
        .level = log::LogLevel::Info,
    };
    console_sink.write(log_record);

    EXPECT_EQ(out.str(),
        "[21:00:00.000][INFO] - Log Message\n"
    );
}

TEST(ConsoleLogSink, LogWithCategory_CorrectlyFormattedLog) {
    std::ostringstream out;
    std::ostringstream err;
    log::ConsoleLogSink console_sink{out, err};
    console_sink.ansi_behavior = log::ConsoleLogSink::AnsiBehavior::ForceNotUse;

    log::LogRecord log_record {
        .message = String("Log Message"),
        .level = log::LogLevel::Info,
        .category = Core
    };
    console_sink.write(log_record);

    EXPECT_EQ(out.str(),
        "[21:00:00.000][INFO][Core] - Log Message\n"
    );
}

TEST(ConsoleLogSink, LogWithCppLocation_CorrectlyFormattedLog) {
    std::ostringstream out;
    std::ostringstream err;
    log::ConsoleLogSink console_sink{out, err};
    console_sink.ansi_behavior = log::ConsoleLogSink::AnsiBehavior::ForceNotUse;

    log::LogRecord log_record {
        .message = String("Log Message"),
        .level = log::LogLevel::Info,
        .trace = trace_of(
            stacktrace::StackFrame {
                .file_path = String("Test/Directory/file.cpp"),
                .line = 10,
                .column = 20,
                .function_name = String("TestFunction()"),
            }
        ),
        .desc = {
            .primary_location = log::LogDesc::PrimaryLocation::TraceTop
        },
    };
    console_sink.write(log_record);

    EXPECT_EQ(out.str(),
        "[21:00:00.000][INFO] - Log Message\n"
        "└─ Test/Directory/file.cpp:10:20 in TestFunction()\n"
    );
}

TEST(ConsoleLogSink, LogWithStackTrace_CorrectlyFormattedLog) {
    std::ostringstream out;
    std::ostringstream err;
    log::ConsoleLogSink console_sink{out, err};
    console_sink.ansi_behavior = log::ConsoleLogSink::AnsiBehavior::ForceNotUse;

    log::LogRecord log_record {
        .message = String("Log Message"),
        .level = log::LogLevel::Error,
        .trace = trace_of(
            stacktrace::StackFrame {
                .file_path = String("Test/Directory/file.cpp"),
                .line = 10,
                .column = 20,
                .function_name = String("TestFunction()"),
            },
            stacktrace::StackFrame {
                .file_path = String("Test/Directory/SubDirectory/file.cpp"),
                .line = 100,
                .column = 10,
                .function_name = String("CalledFunction()"),
            },
            stacktrace::StackFrame {
                .file_path = String("Test/Directory/SubDirectory/file.cpp"),
                .line = 115,
                .column = 10,
                .function_name = String("CalledTwo(int)"),
            }
        ),
        .desc = {
            .primary_location = log::LogDesc::PrimaryLocation::TraceTop
        },
    };
    console_sink.write(log_record);

    EXPECT_EQ(err.str(),
        "[21:00:00.000][ERROR] - Log Message\n"
        "└─ Test/Directory/file.cpp:10:20 in TestFunction()\n"
        "├─ Test/Directory/SubDirectory/file.cpp:100:10 in CalledFunction()\n"
        "└─ Test/Directory/SubDirectory/file.cpp:115:10 in CalledTwo(int)\n"
    );
}

TEST(StackTraceFormat, FrameWithoutSourceFile_ShowsWhatIsKnown) {
    EXPECT_EQ(log::format_frame({.function_name = String("Function()")}), "Function()");
    EXPECT_EQ(log::format_frame({.function_name = String("Function()"), .instruction_address = String("0x10")}), "0x10 in Function()");
    EXPECT_EQ(
        log::format_frame({.function_name = String("Function()"), .module_name = String("game.dll"), .instruction_address = String("0x10")}),
        "game.dll in Function()"
    );
    EXPECT_EQ(log::format_frame({}), "<unknown>");
}

TEST(StackTraceFormat, UnknownLineOrColumn_IsLeftOut) {
    EXPECT_EQ(log::format_frame({.file_path = String("file.cpp"), .line = 10, .column = 20}), "file.cpp:10:20");
    EXPECT_EQ(log::format_frame({.file_path = String("file.cpp"), .line = 10}), "file.cpp:10");
    EXPECT_EQ(log::format_frame({.file_path = String("file.cpp")}), "file.cpp");
    EXPECT_EQ(log::format_frame({.file_path = String("file.cpp"), .column = 20}), "file.cpp");
    EXPECT_EQ(log::format_frame({.file_path = String("file.cpp"), .line = 10, .function_name = String("run()")}), "file.cpp:10 in run()");
}

TEST(Logger, CallLogger_PassAllLogRecordsCorrectly) {
    log::Logger logger{};

    logger.sinks.push_back(std::make_unique<CollectLogSink>());
    auto collect_sink = static_cast<CollectLogSink*>(logger.sinks[0].get());

    logger.log(log::LogLevel::Info, "Info Test");
    logger.log({}, log::LogLevel::Warning, Core, "Warning Test {}", "FORMATED");
    logger.log(
        {},
        trace_of(stacktrace::StackFrame {.line = 555, .function_name = String("testing")}),
        log::LogDesc { .primary_location = log::LogDesc::PrimaryLocation::CppCall },
        log::LogLevel::Error,
        Physics,
        "Error Test {} - {}",
        10,
        "FORMATED"
    );

    ASSERT_EQ(collect_sink->logs.size(), 3);

    {
        const auto& log0 = collect_sink->logs[0];
        EXPECT_EQ(log0.level, log::LogLevel::Info);
        EXPECT_EQ(log0.message, "Info Test");
    }

    {
        const auto& log1 = collect_sink->logs[1];
        EXPECT_EQ(log1.level, log::LogLevel::Warning);
        EXPECT_EQ(log1.category.name, "Core");
        EXPECT_EQ(log1.message, "Warning Test FORMATED");
    }

    {
        const auto& log2 = collect_sink->logs[2];
        EXPECT_EQ(log2.level, log::LogLevel::Error);
        EXPECT_EQ(log2.category.name, "Physics");
        EXPECT_EQ(log2.message, "Error Test 10 - FORMATED");
        EXPECT_EQ(log2.desc.primary_location, log::LogDesc::PrimaryLocation::CppCall);
        ASSERT_TRUE(log2.trace.has_value());
        const auto& [frames] = log2.trace.value();
        ASSERT_EQ(frames.size(), 1);
        EXPECT_EQ(frames[0].line, 555);
        EXPECT_EQ(frames[0].function_name, "testing");
    }
}

TEST(Logger, SuppressedFromAnotherThread_SinksReceiveNothingAfterwards) {
    class CountSink : public log::ILogSink {
    public:
        std::atomic<int> count = 0;

        void write(const log::LogRecord&) override { ++count; }
    };

    log::Logger logger{};
    logger.sinks.push_back(std::make_unique<CountSink>());
    const auto& count = static_cast<CountSink*>(logger.sinks[0].get())->count;

    std::atomic<bool> stop = false;
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&] {
            while (!stop)
                logger.log("Message");
        });
    }

    int late_messages = 0;
    for (int i = 0; i < 20; ++i) {
        logger.set_suppressed(true);
        const int before = count;
        std::this_thread::sleep_for(std::chrono::microseconds(50));
        late_messages += count - before;
        logger.set_suppressed(false);
        std::this_thread::yield();
    }

    stop = true;
    for (auto& thread : threads)
        thread.join();

    EXPECT_EQ(late_messages, 0);
}

TEST(Logger, CallLoggerWhenSuppressed_NotPassAnyLog) {
    log::Logger logger{};

    logger.sinks.push_back(std::make_unique<CollectLogSink>());
    auto sink = static_cast<CollectLogSink*>(logger.sinks[0].get());

    logger.log("Before");
    logger.set_suppressed(true);
    logger.log("Log 1");
    logger.log("Log 2");
    logger.log("Log 3");
    logger.set_suppressed(false);
    logger.log("After");

    ASSERT_EQ(sink->logs.size(), 2);

    {
        const auto& log1 = sink->logs[0];
        EXPECT_EQ(log1.level, log::LogLevel::Info);
        EXPECT_EQ(log1.message, "Before");
    }

    {
        const auto& log2 = sink->logs[1];
        EXPECT_EQ(log2.level, log::LogLevel::Info);
        EXPECT_EQ(log2.message, "After");
    }
}