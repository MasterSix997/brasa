#pragma once

#include <brasa_core/optional.hpp>
#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/domain_info.hpp>
#include <brasa_error/detail/record.hpp>
#include <brasa_error/export.h>

#include <cstdint>

namespace brasa::err {
    /// @brief Reads an error and its causes without owning them.
    ///
    /// Its type does not depend on the domains of the error, so a function that receives an `ErrorView` accepts any error.
    /// Copying an `ErrorView` does not copy the error.
    ///
    /// @pre The error is alive and is not moved while the view is used.
    /// @note Invalidates: changing the error invalidates the message, fields, stack and causes obtained from the view.
    class ErrorView {
    public:
        explicit ErrorView(const detail::ErrorRecord& record) noexcept : m_record(&record) {}

        [[nodiscard]] std::uint64_t domain() const noexcept { return m_record->data.domain ? detail::record_domain(*m_record)->id : 0; }
        [[nodiscard]] StringView domain_name() const noexcept {
            return m_record->data.domain ? detail::record_domain(*m_record)->name : StringView{};
        }
        [[nodiscard]] std::uint32_t code() const noexcept { return m_record->data.code; }

        /// @brief Returns the name of the code, or an empty text if the name is unknown.
        ///
        /// Codes above 128 have a name only if `domain_traits` declares it.
        [[nodiscard]] StringView code_name() const noexcept {
            return m_record->data.domain ? detail::record_domain(*m_record)->code_name(m_record->data.code) : StringView{};
        }
        [[nodiscard]] Origin origin() const noexcept { return {m_record->data.file, m_record->data.function, m_record->data.line}; }

        /// @brief Returns the message, or an empty text if there is none.
        [[nodiscard]] StringView message() const noexcept { return detail::message(*m_record); }

        /// @brief Returns the fields in the order in which they were added.
        [[nodiscard]] Span<const ErrorField> fields() const noexcept { return detail::fields(*m_record); }

        /// @brief Returns the stack captured when the error was created, as return addresses from newest to oldest.
        ///
        /// To find the function and source line of each address, use `stacktrace::resolve_trace()`.
        ///
        /// @return An empty span if the capture is disabled, is not supported on the platform or failed.
        [[nodiscard]] Span<const std::uintptr_t> raw_frames() const noexcept { return detail::raw_frames(*m_record); }

        [[nodiscard]] bool has_cause() const noexcept { return detail::cause(*m_record) != nullptr; }

        /// @brief Returns a view of the immediate cause, or an empty `Optional` if there is no cause.
        [[nodiscard]] Optional<ErrorView> cause() const noexcept {
            if (const detail::ErrorRecord* inner = detail::cause(*m_record))
                return ErrorView(*inner);

            return none;
        }

        /// @brief Returns whether the error belongs to the domain `E`, without checking its causes.
        template<ErrorDomain E>
        [[nodiscard]] bool is() const noexcept {
            return domain() == domain_id<E>();
        }

        /// @brief Returns the code as an `E`, or an empty `Optional` if the error belongs to another domain.
        template<ErrorDomain E>
        [[nodiscard]] Optional<E> as() const noexcept {
            if (!is<E>())
                return none;

            return static_cast<E>(code());
        }

    private:
        friend struct detail::ErrorAccess;
        explicit ErrorView(const brasa_error& record) noexcept
            : m_record(&record) {}

        const brasa_error* m_record;
    };

    /// @brief Returns a readable text with the domain, code, message, fields and origin of the error and of each of its causes.
    ///
    /// The captured stack is not included, because finding its functions requires a search in the debug information.
    /// To show it, pass `raw_frames()` to `stacktrace::resolve_trace()`.
    [[nodiscard]] BRASA_ERROR_API String describe(ErrorView error);
}
