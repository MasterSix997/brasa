#pragma once

/**
 * @file record.hpp
 * @brief Stores error identity, origin and optional diagnostic payload.
 */

#include <brasa_error/detail/storage.h>
#include <brasa_error/export.h>

#include <cstddef>
#include <cstdint>
#include <source_location>
#include <span>
#include <string>
#include <string_view>

namespace brasa::err {
    struct DomainInfo;

    /// @brief Borrows source names and records their line number.
    /// The names must outlive every use of the origin. Unloading their defining module invalidates them.
    struct Origin {
        const char* file;
        const char* function;
        std::uint32_t line;

        [[nodiscard]] static constexpr Origin from(std::source_location site) noexcept {
            return {site.file_name(), site.function_name(), site.line()};
        }
    };

    /// @brief Named diagnostic context, such as a file path or operation name.
    struct ErrorField {
        std::string key;
        std::string value;
    };

    /// @brief Reports whether the compiled library enables origin stack capture.
    /// @note Capture can still fail or be unsupported even when this returns true.
    /// A domain can opt out through `domain_traits<E>::capture_origin_trace`.
    [[nodiscard]] BRASA_ERROR_API bool captures_origin_trace() noexcept;

    /// @brief Reports whether the library was built with the `error_fault` feature.
    /// @note Without it, a failed `unwrap()` or `expect()` prints the error and aborts instead of raising a fault.
    [[nodiscard]] BRASA_ERROR_API bool has_faults() noexcept;

    /// @brief Reports whether the library was built with the `error_crash` feature, which provides `crash::install`.
    [[nodiscard]] BRASA_ERROR_API bool has_crash_handler() noexcept;
}

namespace brasa::err::detail {
    struct ErrorDetails;
    struct ErrorAccess;

    [[nodiscard]] inline const DomainInfo* record_domain(const brasa_error& record) noexcept {
        // SAFETY: live errors store their defining DomainInfo address. The null success value is also accepted.
        return static_cast<const DomainInfo*>(record.data.domain);
    }

    BRASA_ERROR_API void reset_record(brasa_error& record) noexcept;

    /// @brief Owns optional diagnostics alongside inline error identity and origin.
    /// Moving keeps domain, code and origin in the source and transfers ownership of details.
    struct BRASA_ERROR_API ErrorRecord : brasa_error {
        ErrorRecord() noexcept;
        ErrorRecord(const DomainInfo& info, std::uint32_t code, std::source_location origin) noexcept;
        ~ErrorRecord();
        ErrorRecord(ErrorRecord&&) noexcept;
        ErrorRecord& operator=(ErrorRecord&&) noexcept;
        ErrorRecord(const ErrorRecord&) = delete;
        ErrorRecord& operator=(const ErrorRecord&) = delete;
    };

    BRASA_ERROR_API void set_message(ErrorRecord& record, std::string message);
    BRASA_ERROR_API void add_field(ErrorRecord& record, std::string key, std::string value);
    BRASA_ERROR_API void set_cause(ErrorRecord& record, ErrorRecord&& cause);
    [[nodiscard]] BRASA_ERROR_API std::string_view message(const brasa_error& record) noexcept;
    [[nodiscard]] BRASA_ERROR_API std::span<const ErrorField> fields(const brasa_error& record) noexcept;
    [[nodiscard]] BRASA_ERROR_API std::span<const std::uintptr_t> raw_frames(const brasa_error& record) noexcept;
    [[nodiscard]] BRASA_ERROR_API const ErrorRecord* cause(const brasa_error& record) noexcept;

    /// @brief Writes the caller's raw return addresses, newest first, and returns how many were written.
    /// @param out Borrows writable address storage for the call.
    /// @param skip Frames to omit after this function's own frame.
    /// @return Zero when capture is unsupported or unsuccessful.
    BRASA_ERROR_API std::size_t capture_frames(std::span<std::uintptr_t> out, std::size_t skip) noexcept;
}
