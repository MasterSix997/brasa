#include "transport.hpp"

#include <brasa_core/string_view.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace brasa::err::detail {
    void write_restricted(StringView text) noexcept {
        const HANDLE output = GetStdHandle(STD_ERROR_HANDLE);
        if (output == nullptr || output == INVALID_HANDLE_VALUE)
            return;

        DWORD written = 0;
        WriteFile(output, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    }

    void break_if_debugger_attached() noexcept {
        if (IsDebuggerPresent())
            DebugBreak();
    }
}
