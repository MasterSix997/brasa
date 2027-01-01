#pragma once

#include <brasa_core/string_view.hpp>
#include <brasa_error/crash/crash.hpp>

#include <cstdint>
#include <system_error>

namespace brasa::err::crash::detail {
    [[nodiscard]] std::error_code platform_install(const CrashOptions& options) noexcept;
    [[nodiscard]] std::error_code platform_uninstall() noexcept;

    /// @brief Prepares the calling thread and returns what `platform_detach_thread` needs to undo it, or null.
    [[nodiscard]] void* platform_attach_thread() noexcept;
    [[nodiscard]] std::error_code platform_detach_thread(void* state) noexcept;

    /// @brief Some runtimes, such as Microsoft's, keep the terminate handler per thread; this sets it on the calling one.
    void set_terminate_handler_on_this_thread() noexcept;

    /// @brief Writes to stderr with a direct OS call, usable from a signal handler.
    void write_raw(StringView text) noexcept;

    /// @brief Entry point of every platform handler. Writes the crash and calls the callback, unless a crash already did.
    void hard_crash(
        CrashKind kind,
        StringView description,
        int signal,
        std::uint32_t exception_code,
        std::uintptr_t instruction = 0
    ) noexcept;
}
