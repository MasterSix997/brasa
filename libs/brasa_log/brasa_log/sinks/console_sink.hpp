#pragma once
#include <brasa_log/logger.hpp>

namespace brasa::log {

    class ConsoleLogSink : public ILogSink {
    public:
        enum class AnsiBehavior : uint8_t {
            Check,
            ForceUse,
            ForceNotUse,
        };

        LogLevel min_level = LogLevel::Trace;
        AnsiBehavior ansi_behavior = AnsiBehavior::Check;

        ConsoleLogSink();
        ConsoleLogSink(std::ostream& out_stream, std::ostream& err_stream);

        void write(const LogRecord& log) override;

        [[nodiscard]] std::ostream& get_out_stream() const { return *m_out_stream; }
        [[nodiscard]] std::ostream& get_err_stream() const { return *m_err_stream; }
        void set_out_stream(std::ostream& stream) { m_out_stream = &stream; }
        void set_err_stream(std::ostream& stream) { m_err_stream = &stream; }

    private:
        std::ostream* m_out_stream;
        std::ostream* m_err_stream;
    };
}