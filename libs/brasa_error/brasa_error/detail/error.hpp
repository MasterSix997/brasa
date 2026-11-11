#pragma once

/**
 * @file error.hpp
 * @brief Owns typed failures with an origin, diagnostic context and a cause.
 */

#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/domain_info.hpp>
#include <brasa_error/detail/error_view.hpp>
#include <brasa_error/detail/group.hpp>
#include <brasa_error/detail/record.hpp>
#include <brasa_error/export.h>

#include <concepts>
#include <cstdint>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace brasa::err {
    template<typename Spec>
    class Error;

    namespace detail {
        struct ErrorAccess;

        BRASA_ERROR_API std::string field_text(std::int64_t value);
        BRASA_ERROR_API std::string field_text(std::uint64_t value);
        BRASA_ERROR_API std::string field_text(float value);
        BRASA_ERROR_API std::string field_text(double value);
        BRASA_ERROR_API std::string field_text(long double value);
    }

    /// @brief Converts a field value to text. Specialize it to attach your own types with `Error::with`.
    ///
    /// Text, `bool` and numbers work out of the box. Including `brasa_error/format.hpp` adds every type with a `std::formatter`.
    ///
    /// @code
    /// template<> struct brasa::err::FieldValue<EntityId> {
    ///     static std::string text(EntityId id) { return std::to_string(id.index()); }
    /// };
    /// @endcode
    template<typename T>
    struct FieldValue;

    template<typename T>
        requires std::convertible_to<const T&, std::string_view>
    struct FieldValue<T> {
        static std::string text(const T& value) { return std::string(std::string_view(value)); }
    };

    template<>
    struct FieldValue<bool> {
        static std::string text(bool value) { return value ? "true" : "false"; }
    };

    template<typename T>
        requires (std::is_arithmetic_v<T> && !std::same_as<T, bool>)
    struct FieldValue<T> {
        static std::string text(T value) {
            if constexpr (std::is_integral_v<T>) {
                using Integer = std::conditional_t<std::is_signed_v<T>, std::int64_t, std::uint64_t>;
                return detail::field_text(static_cast<Integer>(value));
            } else {
                return detail::field_text(value);
            }
        }
    };

    template<typename T>
    concept FieldValueType = requires(const T& value) {
        { FieldValue<T>::text(value) } -> std::convertible_to<std::string>;
    };

    namespace detail {
        template<typename T>
        struct is_error : std::false_type {};

        template<typename Spec>
        struct is_error<Error<Spec>> : std::true_type {};
    }

    /// @brief Owns a failure identified by an error domain, a code and its recorded origin.
    ///
    /// Errors are move-only. Messages, fields, a cause and captured stack frames belong to an optional payload.
    /// Moving to a wider error specification transfers that payload without allocating or changing the failure's identity.
    ///
    /// @tparam Spec An error domain or Group of domains this error may belong to.
    template<typename Spec>
    class Error {
        static_assert(ErrorSpec<Spec>, "Error requires an error domain or Group");

    public:
        using error_spec = Spec;

        /// @brief Creates a failure from a code in an allowed error domain.
        ///
        /// Does not allocate unless origin stack capture is enabled for the library and the domain.
        /// An explicit origin changes the recorded location, not where the stack is captured.
        template<ErrorDomain Domain>
            requires WidensTo<Domain, Spec>
        explicit Error(Domain code, std::source_location origin = std::source_location::current()) noexcept
            : m_record(domain_info<Domain>(), static_cast<std::uint32_t>(code), origin) {}

        template<typename Other>
            requires (!std::is_same_v<Other, Spec> && WidensTo<Other, Spec>)
        Error(Error<Other>&& other) noexcept : m_record(std::move(other.m_record)) {}

        Error(Error&&) noexcept = default;
        Error& operator=(Error&&) noexcept = default;
        Error(const Error&) = delete;
        Error& operator=(const Error&) = delete;

        /// @return `domain_id()` of the enum this failure was created from, not of a Group.
        [[nodiscard]] std::uint64_t domain() const noexcept { return detail::record_domain(m_record)->id; }
        [[nodiscard]] std::string_view domain_name() const noexcept { return detail::record_domain(m_record)->name; }
        [[nodiscard]] std::uint32_t code() const noexcept { return m_record.data.code; }
        /// @return An empty view when the code has no reflected or declared name.
        [[nodiscard]] std::string_view code_name() const noexcept { return detail::record_domain(m_record)->code_name(m_record.data.code); }
        [[nodiscard]] Origin origin() const noexcept { return {m_record.data.file, m_record.data.function, m_record.data.line}; }

        /// @brief Borrows this error and its full cause chain without exposing its specification.
        /// @note The view is valid while this error is alive and not moved from.
        [[nodiscard]] ErrorView view() const noexcept { return ErrorView(m_record); }

        /// @brief Reports whether a payload exists. Even an empty message creates it.
        [[nodiscard]] bool has_details() const noexcept { return m_record.data.details != nullptr; }

        /// @return An empty view if no message was attached.
        /// @note Replacing the message invalidates the view.
        [[nodiscard]] std::string_view message() const noexcept { return detail::message(m_record); }

        /// @note Fields keep insertion order. Adding a field may invalidate the span.
        [[nodiscard]] std::span<const ErrorField> fields() const noexcept { return detail::fields(m_record); }

        /// @brief Borrows unresolved stack addresses captured when the failure was created.
        /// @return An empty span when capture is disabled, unsupported or unsuccessful.
        [[nodiscard]] std::span<const std::uintptr_t> raw_frames() const noexcept { return detail::raw_frames(m_record); }

        [[nodiscard]] bool has_cause() const noexcept { return detail::cause(m_record) != nullptr; }

        /// @return The immediate cause's domain ID, or zero when no cause is attached.
        [[nodiscard]] std::uint64_t cause_domain() const noexcept {
            const detail::ErrorRecord* inner = detail::cause(m_record);
            return inner ? detail::record_domain(*inner)->id : 0;
        }

        /// @return The immediate cause's code, or zero when no cause is attached.
        /// @note Use has_cause() to tell a missing cause from a cause with code zero.
        [[nodiscard]] std::uint32_t cause_code() const noexcept {
            const detail::ErrorRecord* inner = detail::cause(m_record);
            return inner ? inner->data.code : 0;
        }

        /// @brief Replaces the message. An empty string still creates the payload.
        Error& set_message(std::string text) & {
            detail::set_message(m_record, std::move(text));
            return *this;
        }

        /// @brief Replaces the message. An empty string still creates the payload.
        /// @note Returns the error by value, so a chain on `fail(...)` never leaves a dangling reference.
        [[nodiscard]] Error set_message(std::string text) && {
            detail::set_message(m_record, std::move(text));
            return std::move(*this);
        }

        /// @brief Appends a field, even when another field already has the same key.
        Error& add_field(std::string key, std::string value) & {
            detail::add_field(m_record, std::move(key), std::move(value));
            return *this;
        }

        /// @brief Appends a field, even when another field already has the same key.
        /// @note Returns the error by value, so a chain on `fail(...)` never leaves a dangling reference.
        [[nodiscard]] Error add_field(std::string key, std::string value) && {
            detail::add_field(m_record, std::move(key), std::move(value));
            return std::move(*this);
        }

        /// @brief Appends a field whose value is converted to text by `FieldValue`.
        ///
        /// @code
        /// return err::fail(FileError::ReadFailed).with("path", path).with(ERR_FIELD(offset));
        /// @endcode
        template<typename Value>
            requires FieldValueType<std::remove_cvref_t<Value>>
        Error& with(std::string key, const Value& value) & {
            return add_field(std::move(key), FieldValue<std::remove_cvref_t<Value>>::text(value));
        }

        /// @brief Appends a field whose value is converted to text by `FieldValue`.
        /// @note Returns the error by value, so a chain on `fail(...)` never leaves a dangling reference.
        template<typename Value>
            requires FieldValueType<std::remove_cvref_t<Value>>
        [[nodiscard]] Error with(std::string key, const Value& value) && {
            add_field(std::move(key), FieldValue<std::remove_cvref_t<Value>>::text(value));
            return std::move(*this);
        }

        /// @brief Keeps an earlier failure as this error's cause, replacing any previous cause.
        ///
        /// The cause may belong to domains outside Spec. This error's own domain, code and origin do not change.
        template<typename Other>
            requires ErrorSpec<Other>
        Error& set_cause(Error<Other>&& cause) & {
            detail::set_cause(m_record, std::move(cause.m_record));
            return *this;
        }

        /// @brief Keeps an earlier failure as this error's cause, replacing any previous cause.
        /// @note Returns the error by value, so a chain on `fail(...)` never leaves a dangling reference.
        template<typename Other>
            requires ErrorSpec<Other>
        [[nodiscard]] Error set_cause(Error<Other>&& cause) && {
            detail::set_cause(m_record, std::move(cause.m_record));
            return std::move(*this);
        }

    private:
        template<typename>
        friend class Error;
        friend struct detail::ErrorAccess;

        detail::ErrorRecord m_record;
    };

    namespace detail {
        /// @brief Gives the library's type-erased parts, such as faults, the record inside an Error.
        struct ErrorAccess {
            static ErrorView view(const brasa_error& record) noexcept { return ErrorView(record); }

            template<typename Spec>
            static ErrorRecord& record(Error<Spec>& error) noexcept {
                return error.m_record;
            }

            template<typename Spec>
            static ErrorRecord&& record(Error<Spec>&& error) noexcept {
                return std::move(error.m_record);
            }
        };
    }

    /// @brief Creates an error whose specification is the domain of code.
    ///
    /// Does not allocate unless origin stack capture is enabled for the library and the domain.
    /// For a message, include `brasa_error/format.hpp` and pass a format string after the code.
    template<ErrorDomain Domain>
    [[nodiscard]] Error<Domain> fail(Domain code, std::source_location origin = std::source_location::current()) noexcept {
        return Error<Domain>(code, origin);
    }
}

/// @brief Field key and value from one expression: `with(ERR_FIELD(desc.size))` is `with("desc.size", desc.size)`.
#define ERR_FIELD(expr) #expr, (expr)
