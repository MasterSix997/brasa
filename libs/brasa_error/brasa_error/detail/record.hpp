#pragma once

#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/type/relocatable.hpp>
#include <brasa_error/detail/storage.h>
#include <brasa_error/export.h>

#include <cstddef>
#include <cstdint>
#include <source_location>

namespace brasa::err {
    struct DomainInfo;

    /// @brief Holds the source location where an error was created.
    ///
    /// `file` and `function` are null-terminated strings that `Origin` does not own. Both are null if there is no location.
    /// They are valid while the module that created the error is loaded.
    struct Origin {
        const char* file;
        const char* function;
        std::uint32_t line;

        [[nodiscard]] static constexpr Origin from(std::source_location site) noexcept {
            return {site.file_name(), site.function_name(), site.line()};
        }
    };

    /// @brief Holds a named value that gives context to an error, such as the path of a file.
    ///
    /// A field cannot be copied. To keep its texts after the error is destroyed, call `copy()` on `key` and `value`.
    struct ErrorField {
        String key;
        String value;
    };

    /// @brief Returns whether the library was built to capture the stack when an error is created.
    ///
    /// A domain can disable the capture for its errors with `domain_traits<E>::capture_origin_trace`.
    /// Even if this returns `true`, an error has no stack if the platform does not support the capture or if it fails.
    [[nodiscard]] BRASA_ERROR_API bool captures_origin_trace() noexcept;

    /// @brief Returns whether the library was built with support for faults.
    ///
    /// Without it, `unwrap()` and `expect()` print the error and abort on failure instead of raising a fault.
    [[nodiscard]] BRASA_ERROR_API bool has_faults() noexcept;

    /// @brief Returns whether the library was built with the crash handler, which is installed by `crash::install()`.
    [[nodiscard]] BRASA_ERROR_API bool has_crash_handler() noexcept;
}

BRASA_TRIVIALLY_RELOCATABLE(brasa::err::ErrorField);

namespace brasa::err::detail {
    struct ErrorDetails;
    struct ErrorAccess;

    [[nodiscard]] inline const DomainInfo* record_domain(const brasa_error& record) noexcept {
        // SAFETY: `domain` points to the `DomainInfo` of the error, or is null in a record that holds no error.
        return static_cast<const DomainInfo*>(record.data.domain);
    }

    /// @brief Frees the details and zeroes the record, which then holds no error.
    BRASA_ERROR_API void reset_record(brasa_error& record) noexcept;

    /// @brief Owns the details of a `brasa_error` and frees them in its destructor.
    ///
    /// Moving transfers the details. The source keeps its domain, code and origin.
    struct BRASA_ERROR_API ErrorRecord : brasa_error {
        ErrorRecord() noexcept;
        ErrorRecord(const DomainInfo& info, std::uint32_t code, std::source_location origin) noexcept;
        ~ErrorRecord();
        ErrorRecord(ErrorRecord&&) noexcept;
        ErrorRecord& operator=(ErrorRecord&&) noexcept;
        ErrorRecord(const ErrorRecord&) = delete;
        ErrorRecord& operator=(const ErrorRecord&) = delete;
    };

    /// @brief Replaces the message.
    ///
    /// Like `add_field()` and `set_cause()`, allocates the details if the record has none.
    BRASA_ERROR_API void set_message(ErrorRecord& record, String message);
    BRASA_ERROR_API void add_field(ErrorRecord& record, String key, String value);
    BRASA_ERROR_API void set_cause(ErrorRecord& record, ErrorRecord&& cause);
    [[nodiscard]] BRASA_ERROR_API StringView message(const brasa_error& record) noexcept;
    [[nodiscard]] BRASA_ERROR_API Span<const ErrorField> fields(const brasa_error& record) noexcept;
    [[nodiscard]] BRASA_ERROR_API Span<const std::uintptr_t> raw_frames(const brasa_error& record) noexcept;
    [[nodiscard]] BRASA_ERROR_API const ErrorRecord* cause(const brasa_error& record) noexcept;

    /// @brief Writes the return addresses of the current call stack, from newest to oldest.
    ///
    /// @param out Receives the addresses. If it is too small, the oldest ones are left out.
    /// @param skip Number of frames to leave out, starting with the caller of this function. If zero, the caller is the first frame.
    /// @return The number of addresses written, or zero if the capture is not supported on the platform or fails.
    BRASA_ERROR_API std::size_t capture_frames(Span<std::uintptr_t> out, std::size_t skip) noexcept;
}
