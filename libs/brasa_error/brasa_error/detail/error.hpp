#pragma once

#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/domain_info.hpp>
#include <brasa_error/detail/error_view.hpp>
#include <brasa_error/detail/group.hpp>
#include <brasa_error/detail/record.hpp>
#include <brasa_error/export.h>

#include <concepts>
#include <cstdint>
#include <source_location>
#include <type_traits>
#include <utility>

namespace brasa::err {
    template<typename Spec>
    class Error;

    namespace detail {
        struct ErrorAccess;

        BRASA_ERROR_API String field_text(std::int64_t value);
        BRASA_ERROR_API String field_text(std::uint64_t value);
        BRASA_ERROR_API String field_text(float value);
        BRASA_ERROR_API String field_text(double value);
        BRASA_ERROR_API String field_text(long double value);
    }

    /// @brief Converts a value to the text of an error field, for `Error::with()`.
    ///
    /// It is already defined for `bool`, numbers and types that convert to `StringView`. A `char` is a number here, so `'a'` becomes `97`.
    /// `brasa_error/format.hpp` adds the types that have a `std::formatter`.
    ///
    /// For any other type, specialize it with a static function `text()` that returns a `String`.
    /// Another return type, such as `std::string`, is not accepted.
    ///
    /// @code
    /// template<>
    /// struct brasa::err::FieldValue<EntityId> {
    ///     static brasa::String text(EntityId id) { return brasa::String(std::to_string(id.index())); }
    /// };
    /// @endcode
    template<typename T>
    struct FieldValue;

    template<typename T>
        requires std::convertible_to<const T&, StringView>
    struct FieldValue<T> {
        static String text(const T& value) { return String(StringView(value)); }
    };

    template<>
    struct FieldValue<bool> {
        static String text(bool value) { return String(value ? "true" : "false"); }
    };

    template<typename T>
        requires (std::is_arithmetic_v<T> && !std::same_as<T, bool>)
    struct FieldValue<T> {
        static String text(T value) {
            if constexpr (std::is_integral_v<T>) {
                using Integer = std::conditional_t<std::is_signed_v<T>, std::int64_t, std::uint64_t>;
                return detail::field_text(static_cast<Integer>(value));
            } else {
                return detail::field_text(value);
            }
        }
    };

    /// @brief Accepts the types that `Error::with()` can convert to text through `FieldValue`.
    template<typename T>
    concept FieldValueType = requires(const T& value) {
        { FieldValue<T>::text(value) } -> std::same_as<String>;
    };

    namespace detail {
        template<typename T>
        struct is_error : std::false_type {};

        template<typename Spec>
        struct is_error<Error<Spec>> : std::true_type {};
    }

    /// @brief Describes a failure by its error domain, its code and the source location where it was created.
    ///
    /// An error can also have details: a message, fields, another error as its cause, and the stack captured when it was created.
    /// The details are stored in a separate block of memory, allocated only when the error gets the first one.
    ///
    /// Errors can be moved but not copied. Moving an error transfers its details without allocating.
    /// The source keeps its domain, code and origin, but is left without details.
    /// An error can also be moved to an `Error` whose specification allows all of its domains, such as a larger `Group`.
    ///
    /// A text passed as a `StringView` is copied. A text passed as a `String&&` is not, because the error takes its memory.
    ///
    /// If an allocation fails, the error reports `FailureKind::OutOfMemory` through `brasa::fail()`, which does not return.
    /// The only exception is the captured stack. Without memory for it, the error is created without the stack.
    ///
    /// @tparam Spec The error domain, or the `Group` of domains, that the error can belong to.
    /// @note Invalidates: changing, moving or destroying the error invalidates the message, fields and stack obtained from it.
    template<typename Spec>
    class Error {
        static_assert(ErrorSpec<Spec>, "Error requires an error domain or Group");

    public:
        using error_spec = Spec;

        /// @brief Creates an error from a code of a domain allowed by `Spec`.
        ///
        /// @param code The error code. Its type determines the domain.
        /// @param origin Source location stored in the error, by default the location of the call. It does not change the captured stack.
        /// @note Cost: allocates only to store the captured stack. `captures_origin_trace()` tells whether the library captures it.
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

        /// @brief Returns the ID of the domain that the code belongs to, as given by `domain_id()`.
        ///
        /// If `Spec` is a `Group`, this is the ID of one of its domains.
        [[nodiscard]] std::uint64_t domain() const noexcept { return detail::record_domain(m_record)->id; }
        [[nodiscard]] StringView domain_name() const noexcept { return detail::record_domain(m_record)->name; }
        [[nodiscard]] std::uint32_t code() const noexcept { return m_record.data.code; }
        /// @brief Returns the name of the code, or an empty text if the name is unknown.
        ///
        /// Codes above 128 have a name only if `domain_traits` declares it.
        [[nodiscard]] StringView code_name() const noexcept { return detail::record_domain(m_record)->code_name(m_record.data.code); }
        [[nodiscard]] Origin origin() const noexcept { return {m_record.data.file, m_record.data.function, m_record.data.line}; }

        /// @brief Returns a view that reads the error and its causes, and whose type does not depend on `Spec`.
        ///
        /// The view is valid while the error is alive and is not moved.
        [[nodiscard]] ErrorView view() const noexcept { return ErrorView(m_record); }

        /// @brief Returns whether the error has any details.
        ///
        /// An empty message and a captured stack also count.
        [[nodiscard]] bool has_details() const noexcept { return m_record.data.details != nullptr; }

        /// @brief Returns the message, or an empty text if there is none.
        [[nodiscard]] StringView message() const noexcept { return detail::message(m_record); }

        /// @brief Returns the fields in the order in which they were added.
        [[nodiscard]] Span<const ErrorField> fields() const noexcept { return detail::fields(m_record); }

        /// @brief Returns the stack captured when the error was created, as return addresses from newest to oldest.
        ///
        /// To find the function and source line of each address, use `stacktrace::resolve_trace()`.
        ///
        /// @return An empty span if the capture is disabled, is not supported on the platform or failed.
        [[nodiscard]] Span<const std::uintptr_t> raw_frames() const noexcept { return detail::raw_frames(m_record); }

        [[nodiscard]] bool has_cause() const noexcept { return detail::cause(m_record) != nullptr; }

        /// @brief Returns the domain ID of the immediate cause, or zero if there is no cause.
        [[nodiscard]] std::uint64_t cause_domain() const noexcept {
            const detail::ErrorRecord* inner = detail::cause(m_record);
            return inner ? detail::record_domain(*inner)->id : 0;
        }

        /// @brief Returns the code of the immediate cause, or zero if there is no cause.
        ///
        /// Zero can also be the code of a cause. Use `has_cause()` to check whether there is one.
        [[nodiscard]] std::uint32_t cause_code() const noexcept {
            const detail::ErrorRecord* inner = detail::cause(m_record);
            return inner ? inner->data.code : 0;
        }

        /// @brief Replaces the message with a copy of `text`.
        Error& set_message(StringView text) & { return set_message(String(text)); }

        /// @brief Replaces the message with a copy of `text`.
        ///
        /// @return The error by value, so that a chain that starts with `err::fail()` does not return a reference to a temporary.
        [[nodiscard]] Error set_message(StringView text) && { return std::move(*this).set_message(String(text)); }

        /// @brief Replaces the message with `text`, without copying it.
        ///
        /// @pre The allocator of `text` outlives the error and any other `Error` that it is moved to.
        Error& set_message(String&& text) & {
            detail::set_message(m_record, std::move(text));
            return *this;
        }

        /// @brief Replaces the message with `text`, without copying it.
        ///
        /// @return The error by value, so that a chain that starts with `err::fail()` does not return a reference to a temporary.
        /// @pre The allocator of `text` outlives the error and any other `Error` that it is moved to.
        [[nodiscard]] Error set_message(String&& text) && {
            detail::set_message(m_record, std::move(text));
            return std::move(*this);
        }

        /// @brief Adds a field with copies of `key` and `value`.
        ///
        /// If another field has the same key, both are kept.
        Error& add_field(StringView key, StringView value) & { return add_field(key, String(value)); }

        /// @brief Adds a field with copies of `key` and `value`.
        ///
        /// If another field has the same key, both are kept.
        ///
        /// @return The error by value, so that a chain that starts with `err::fail()` does not return a reference to a temporary.
        [[nodiscard]] Error add_field(StringView key, StringView value) && { return std::move(*this).add_field(key, String(value)); }

        /// @brief Adds a field with a copy of `key`, without copying `value`.
        ///
        /// If another field has the same key, both are kept.
        ///
        /// @pre The allocator of `value` outlives the error and any other `Error` that it is moved to.
        Error& add_field(StringView key, String&& value) & {
            detail::add_field(m_record, String(key), std::move(value));
            return *this;
        }

        /// @brief Adds a field with a copy of `key`, without copying `value`.
        ///
        /// If another field has the same key, both are kept.
        ///
        /// @return The error by value, so that a chain that starts with `err::fail()` does not return a reference to a temporary.
        /// @pre The allocator of `value` outlives the error and any other `Error` that it is moved to.
        [[nodiscard]] Error add_field(StringView key, String&& value) && {
            detail::add_field(m_record, String(key), std::move(value));
            return std::move(*this);
        }

        /// @brief Adds a field with a copy of `key` and with `value` converted to text by `FieldValue`.
        ///
        /// If another field has the same key, both are kept.
        /// A `String` is copied, even if it is passed with `std::move()`. To avoid the copy, use `add_field()`.
        template<typename Value>
            requires FieldValueType<std::remove_cvref_t<Value>>
        Error& with(StringView key, const Value& value) & {
            return add_field(key, FieldValue<std::remove_cvref_t<Value>>::text(value));
        }

        /// @brief Adds a field with a copy of `key` and with `value` converted to text by `FieldValue`.
        ///
        /// If another field has the same key, both are kept.
        /// A `String` is copied, even if it is passed with `std::move()`. To avoid the copy, use `add_field()`.
        ///
        /// @code
        /// return err::fail(FileError::ReadFailed).with("path", path).with(ERR_FIELD(offset));
        /// @endcode
        ///
        /// @return The error by value, so that a chain that starts with `err::fail()` does not return a reference to a temporary.
        template<typename Value>
            requires FieldValueType<std::remove_cvref_t<Value>>
        [[nodiscard]] Error with(StringView key, const Value& value) && {
            add_field(key, FieldValue<std::remove_cvref_t<Value>>::text(value));
            return std::move(*this);
        }

        /// @brief Stores another error as the cause of this one, replacing the previous cause.
        ///
        /// `cause` can belong to any domain, even one that `Spec` does not allow. It keeps its own details and causes.
        template<typename Other>
            requires ErrorSpec<Other>
        Error& set_cause(Error<Other>&& cause) & {
            detail::set_cause(m_record, std::move(cause.m_record));
            return *this;
        }

        /// @brief Stores another error as the cause of this one, replacing the previous cause.
        ///
        /// `cause` can belong to any domain, even one that `Spec` does not allow. It keeps its own details and causes.
        ///
        /// @return The error by value, so that a chain that starts with `err::fail()` does not return a reference to a temporary.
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
        /// @brief Gives access to the record of an `Error`, for the parts of the library that do not depend on `Spec`, such as faults.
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

    /// @brief Creates an error from a code.
    ///
    /// To also add a formatted message, include `brasa_error/format.hpp` and pass a format string and its arguments after the code.
    ///
    /// @param code The error code. Its type determines the domain.
    /// @param origin Source location stored in the error, by default the location of the call. It does not change the captured stack.
    /// @note Cost: allocates only to store the captured stack. `captures_origin_trace()` tells whether the library captures it.
    template<ErrorDomain Domain>
    [[nodiscard]] Error<Domain> fail(Domain code, std::source_location origin = std::source_location::current()) noexcept {
        return Error<Domain>(code, origin);
    }
}

/// @brief Gives `Error::with()` a field named after the expression that produces its value.
///
/// `with(ERR_FIELD(desc.size))` is the same as `with("desc.size", desc.size)`.
#define ERR_FIELD(expr) #expr, (expr)
