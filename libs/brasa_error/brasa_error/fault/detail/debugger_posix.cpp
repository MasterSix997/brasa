#include "transport.hpp"

#include <brasa_core/string_view.hpp>

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace brasa::err::detail {
    namespace {
        // Linux names the tracing process in /proc; elsewhere no debugger is assumed, so a fault never stops the process.
        bool debugger_attached() noexcept {
            std::FILE* status = std::fopen("/proc/self/status", "r");
            if (!status)
                return false;

            char line[256];
            bool attached = false;
            while (std::fgets(line, sizeof(line), status)) {
                if (std::strncmp(line, "TracerPid:", 10) == 0) {
                    const char* digit = line + 10;
                    while (*digit == ' ' || *digit == '\t')
                        ++digit;

                    attached = *digit != '0' && *digit != '\n' && *digit != '\0';
                    break;
                }
            }
            std::fclose(status);
            return attached;
        }
    }

    void write_restricted(StringView text) noexcept {
        while (!text.empty()) {
            const auto count = ::write(STDERR_FILENO, text.data(), text.size());
            if (count <= 0)
                return;

            text = text.substr(static_cast<std::uint32_t>(count));
        }
    }

    void break_if_debugger_attached() noexcept {
        if (debugger_attached())
            std::raise(SIGTRAP);
    }
}
