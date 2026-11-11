#pragma once

/**
 * @file error_view.hpp
 * @brief Inspects failures and their cause chains without taking ownership.
 */

#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/domain_info.hpp>
#include <brasa_error/detail/record.hpp>
#include <brasa_error/export.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace brasa::err {
    /// @brief Borrows an error and its cause chain for inspection and reporting.
    /// @note The owner must outlive the view and must not be moved from while the view is used.
    /// Replacing a message or cause, or adding fields, can invalidate earlier strings, spans and cause views.
    class ErrorView {
    public:
        explicit ErrorView(const detail::ErrorRecord& record) noexcept : m_record(&record) {}

        [[nodiscard]] std::uint64_t domain() const noexcept { return m_record->data.domain ? detail::record_domain(*m_record)->id : 0; }
        [[nodiscard]] std::string_view domain_name() const noexcept {
            return m_record->data.domain ? detail::record_domain(*m_record)->name : std::string_view{};
        }
        [[nodiscard]] std::uint32_t code() const noexcept { return m_record->data.code; }
        /// @return An empty view when the code has no reflected or declared name.
        [[nodiscard]] std::string_view code_name() const noexcept {
            return m_record->data.domain ? detail::record_domain(*m_record)->code_name(m_record->data.code) : std::string_view{};
        }
        [[nodiscard]] Origin origin() const noexcept { return {m_record->data.file, m_record->data.function, m_record->data.line}; }
        [[nodiscard]] std::string_view message() const noexcept { return detail::message(*m_record); }
        [[nodiscard]] std::span<const ErrorField> fields() const noexcept { return detail::fields(*m_record); }
        [[nodiscard]] std::span<const std::uintptr_t> raw_frames() const noexcept { return detail::raw_frames(*m_record); }

        [[nodiscard]] bool has_cause() const noexcept { return detail::cause(*m_record) != nullptr; }

        /// @return The immediate cause, or nothing when this error has none.
        [[nodiscard]] std::optional<ErrorView> cause() const noexcept {
            if (const detail::ErrorRecord* inner = detail::cause(*m_record))
                return ErrorView(*inner);

            return std::nullopt;
        }

        template<ErrorDomain E>
        [[nodiscard]] bool is() const noexcept {
            return domain() == domain_id<E>();
        }

        /// @return The code as `E`, or nothing when the error belongs to another domain.
        template<ErrorDomain E>
        [[nodiscard]] std::optional<E> as() const noexcept {
            if (!is<E>())
                return std::nullopt;

            return static_cast<E>(code());
        }

    private:
        friend struct detail::ErrorAccess;
        explicit ErrorView(const brasa_error& record) noexcept
            : m_record(&record) {}

        const brasa_error* m_record;
    };

    /// @brief Describes identity, message, fields, origin and the full cause chain.
    /// @note Captured stack frames are left out, because resolving symbols is too slow for this path.
    [[nodiscard]] BRASA_ERROR_API std::string describe(ErrorView error);
}
