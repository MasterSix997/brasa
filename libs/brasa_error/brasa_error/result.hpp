#pragma once

/**
 * @file result.hpp
 * @brief Returns success values or typed failures with access, fallback and composition operations.
 */

#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/error.hpp>
#include <brasa_error/detail/group.hpp>
#include <brasa_error/detail/record.hpp>
#include <brasa_error/export.h>

#include <functional>
#include <memory>
#include <new>
#include <source_location>
#include <string_view>
#include <type_traits>
#include <utility>

namespace brasa::err {
    template<typename T, typename Spec>
        requires((std::is_void_v<T> || std::is_object_v<T>) && !std::is_array_v<T>)
    class [[nodiscard]] Result;

    namespace detail {
        /// @brief Aborts the process after a checked access to the alternative that is not active.
        [[noreturn]] BRASA_ERROR_API void bad_result_access() noexcept;

        /// @brief Takes the error of a failed `unwrap()` or `expect()`; `expect` has already added its note as a field.
        /// @note Raises an `UnhandledError` fault when `has_faults()` is true; otherwise prints the error and aborts.
        [[noreturn]] BRASA_ERROR_API void raise_failed_unwrap(ErrorRecord&& error, std::source_location site);
        BRASA_ERROR_API void add_expect_note(ErrorRecord& error, std::string_view note);

        template<typename T>
        struct is_result : std::false_type {};

        template<typename T, typename Spec>
        struct is_result<Result<T, Spec>> : std::true_type {};
    }

    /// @brief Represents an operation that has no value on success.
    template<typename Spec>
    using Status = Result<void, Spec>;

    /// @brief Stores a success value or an owned typed failure.
    ///
    /// Results are move-only. Moving keeps the source's success or failure state and leaves only its payload moved from.
    /// Checked access aborts when the requested alternative is not active; `assume_*` access does not check.
    ///
    /// @tparam Spec The error domain or Group of domains allowed on failure.
    template<typename T, typename Spec>
        requires((std::is_void_v<T> || std::is_object_v<T>) && !std::is_array_v<T>)
    class Result {
        static_assert(ErrorSpec<Spec>, "Result requires an `error domain` or `group`");
        static_assert(!std::is_void_v<T>, "Use `Status` for void");

        union Storage {
            T value;
            Error<Spec> error;

            Storage() noexcept {}
            ~Storage() {}

            template<typename... Args>
            void construct_value(Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>) {
                if constexpr (std::is_const_v<T> || std::is_volatile_v<T>)
                    ::new (const_cast<void*>(static_cast<const volatile void*>(std::addressof(value)))) T(std::forward<Args>(args)...);
                else
                    std::construct_at(std::addressof(value), std::forward<Args>(args)...);
            }
        };

    public:
        using value_type = T;
        using error_spec = Spec;

        /// @brief Constructs the success value in place.
        template<typename... Args>
            requires std::is_constructible_v<T, Args...>
        explicit Result(std::in_place_t, Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>)
            : m_has_value(true) {
            m_storage.construct_value(std::forward<Args>(args)...);
        }

        /// @brief Constructs a successful result from a value.
        /// @note Errors, Results and codes of an allowed domain are excluded, so a failure is never taken for a success value.
        template<typename U = T>
            requires (
                !std::is_same_v<std::remove_cvref_t<U>, Result>
                && !std::is_same_v<std::remove_cvref_t<U>, std::in_place_t>
                && !detail::is_error<std::remove_cvref_t<U>>::value
                && !detail::is_result<std::remove_cvref_t<U>>::value
                && !(ErrorDomain<std::remove_cvref_t<U>> && WidensTo<std::remove_cvref_t<U>, Spec>)
                && std::is_constructible_v<T, U&&>
            )
        explicit(!std::is_convertible_v<U&&, T>)
        Result(U&& value) noexcept(std::is_nothrow_constructible_v<T, U&&>)
            : m_has_value(true) {
            m_storage.construct_value(std::forward<U>(value));
        }

        template<typename Other>
            requires WidensTo<Other, Spec>
        Result(Error<Other>&& error) noexcept : m_has_value(false) {
            std::construct_at(&m_storage.error, std::move(error));
        }

        Result(Result&& other) noexcept(std::is_nothrow_move_constructible_v<T>)
            requires std::is_move_constructible_v<T>
            : m_has_value(other.m_has_value) {
            if (m_has_value)
                m_storage.construct_value(std::move(other.m_storage.value));
            else
                std::construct_at(&m_storage.error, std::move(other.m_storage.error));
        }

        /// @brief Widens the error specification; the success type and the active alternative are kept.
        template<typename Other>
            requires (
                !std::is_same_v<Other, Spec>
                && WidensTo<Other, Spec>
                && std::is_move_constructible_v<T>
            )
        Result(Result<T, Other>&& other) noexcept(std::is_nothrow_move_constructible_v<T>)
            : m_has_value(other.has_value()) {
            if (m_has_value)
                m_storage.construct_value(std::move(other).value());
            else
                std::construct_at(&m_storage.error, std::move(other).error());
        }

        Result(const Result&) = delete;
        Result& operator=(const Result&) = delete;

        /// @brief Requires T to move-construct and destroy without throwing, so switching alternatives never leaves the result empty.
        /// @note T's move assignment may still throw.
        Result& operator=(Result&& other) noexcept(std::is_nothrow_move_assignable_v<T>)
            requires (
                std::is_nothrow_move_constructible_v<T>
                && std::is_move_assignable_v<T>
                && std::is_nothrow_destructible_v<T>
            ) {
            if (this == &other)
                return *this;

            if (m_has_value && other.m_has_value) {
                m_storage.value = std::move(other.m_storage.value);
            } else if (!m_has_value && !other.m_has_value) {
                m_storage.error = std::move(other.m_storage.error);
            } else if (m_has_value) {
                std::destroy_at(std::addressof(m_storage.value));
                std::construct_at(&m_storage.error, std::move(other.m_storage.error));
                m_has_value = false;
            } else {
                std::destroy_at(&m_storage.error);
                m_storage.construct_value(std::move(other.m_storage.value));
                m_has_value = true;
            }

            return *this;
        }

        ~Result() {
            if (m_has_value)
                std::destroy_at(std::addressof(m_storage.value));
            else
                std::destroy_at(&m_storage.error);
        }

        [[nodiscard]] bool has_value() const noexcept { return m_has_value; }
        [[nodiscard]] explicit operator bool() const noexcept { return m_has_value; }

        /// @brief Borrows the active success value after the caller has checked has_value().
        /// @pre `has_value()` is true; otherwise the behavior is undefined.
        [[nodiscard]] T& assume_value() & noexcept { return m_storage.value; }

        /// @brief Borrows the active success value after the caller has checked has_value().
        /// @pre `has_value()` is true; otherwise the behavior is undefined.
        [[nodiscard]] const T& assume_value() const& noexcept { return m_storage.value; }

        /// @brief Borrows the active success value after the caller has checked has_value().
        /// @pre `has_value()` is true; otherwise the behavior is undefined.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] T&& assume_value() && noexcept { return std::move(m_storage.value); }

        /// @brief Borrows the active success value after the caller has checked has_value().
        /// @pre `has_value()` is true; otherwise the behavior is undefined.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] const T&& assume_value() const&& noexcept { return std::move(m_storage.value); }

        /// @brief Borrows the active error after the caller has checked has_value().
        /// @pre `has_value()` is false; otherwise the behavior is undefined.
        [[nodiscard]] Error<Spec>& assume_error() & noexcept { return m_storage.error; }

        /// @brief Borrows the active error after the caller has checked has_value().
        /// @pre `has_value()` is false; otherwise the behavior is undefined.
        [[nodiscard]] const Error<Spec>& assume_error() const& noexcept { return m_storage.error; }

        /// @brief Borrows the active error after the caller has checked has_value().
        /// @pre `has_value()` is false; otherwise the behavior is undefined.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] Error<Spec>&& assume_error() && noexcept { return std::move(m_storage.error); }

        /// @brief Borrows the active error after the caller has checked has_value().
        /// @pre `has_value()` is false; otherwise the behavior is undefined.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] const Error<Spec>&& assume_error() const&& noexcept { return std::move(m_storage.error); }

        /// @brief Checks the active alternative before borrowing the success value.
        /// @warning Aborts the process on failure. Use `unwrap()` to have the error printed.
        [[nodiscard]] T& value() & noexcept {
            if (!m_has_value)
                detail::bad_result_access();

            return m_storage.value;
        }

        /// @brief Checks the active alternative before borrowing the success value.
        /// @warning Aborts the process on failure. Use `unwrap()` to have the error printed.
        [[nodiscard]] const T& value() const& noexcept {
            if (!m_has_value) {
                detail::bad_result_access();
            }
            return m_storage.value;
        }

        /// @brief Checks the active alternative before borrowing the success value.
        /// @warning Aborts the process on failure. Use `unwrap()` to have the error printed.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] T&& value() && noexcept {
            if (!m_has_value) {
                detail::bad_result_access();
            }
            return std::move(m_storage.value);
        }

        /// @brief Checks the active alternative before borrowing the success value.
        /// @warning Aborts the process on failure. Use `unwrap()` to have the error printed.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] const T&& value() const&& noexcept {
            if (!m_has_value) {
                detail::bad_result_access();
            }
            return std::move(m_storage.value);
        }

        /// @brief Checks the active alternative before borrowing the error.
        /// @warning Aborts the process on success.
        [[nodiscard]] Error<Spec>& error() & noexcept {
            if (m_has_value) {
                detail::bad_result_access();
            }
            return m_storage.error;
        }

        /// @brief Checks the active alternative before borrowing the error.
        /// @warning Aborts the process on success.
        [[nodiscard]] const Error<Spec>& error() const& noexcept {
            if (m_has_value) {
                detail::bad_result_access();
            }
            return m_storage.error;
        }

        /// @brief Checks the active alternative before borrowing the error.
        /// @warning Aborts the process on success.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] Error<Spec>&& error() && noexcept {
            if (m_has_value) {
                detail::bad_result_access();
            }
            return std::move(m_storage.error);
        }

        /// @brief Checks the active alternative before borrowing the error.
        /// @warning Aborts the process on success.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] const Error<Spec>&& error() const&& noexcept {
            if (m_has_value) {
                detail::bad_result_access();
            }
            return std::move(m_storage.error);
        }

        /// @brief Moves the success value out, for callers that treat failure as a bug.
        /// @warning On failure, raises an `UnhandledError` fault when `has_faults()` is true; otherwise prints the error and aborts.
        [[nodiscard]] T unwrap(std::source_location site = std::source_location::current()) && {
            if (m_has_value) {
                return std::move(m_storage.value);
            }
            detail::raise_failed_unwrap(detail::ErrorAccess::record(std::move(m_storage.error)), site);
        }

        /// @brief Unwraps with an expectation note attached on failure.
        /// @param note Added to the error as the `expect` field, only on failure.
        [[nodiscard]] T expect(std::string_view note, std::source_location site = std::source_location::current()) && {
            if (m_has_value) {
                return std::move(m_storage.value);
            }
            auto& failure = m_storage.error;
            detail::add_expect_note(detail::ErrorAccess::record(failure), note);
            detail::raise_failed_unwrap(detail::ErrorAccess::record(std::move(failure)), site);
        }

        /// @brief Moves the success value out, or builds T from fallback. The error is dropped without a report.
        /// @note fallback is evaluated even on success. Use `unwrap_or_else()` when it is costly to compute.
        template<typename U>
            requires std::is_constructible_v<T, U&&>
        [[nodiscard]] T unwrap_or(U&& fallback) && {
            if (m_has_value) {
                return std::move(m_storage.value);
            }
            return T(std::forward<U>(fallback));
        }

        /// @brief Moves the success value out, or builds T from what fallback returns for the error.
        template<typename F>
            requires std::is_constructible_v<T, std::invoke_result_t<F, Error<Spec>&&>>
        [[nodiscard]] T unwrap_or_else(F&& fallback) && {
            if (m_has_value) {
                return std::move(m_storage.value);
            }
            return T(std::invoke(std::forward<F>(fallback), std::move(m_storage.error)));
        }

        /// @brief Calls next with the success value. A failure skips next and is moved into next's Result type.
        template<typename F>
        [[nodiscard]] auto and_then(F&& next) && {
            using Next = std::remove_cvref_t<std::invoke_result_t<F, T&&>>;
            static_assert(detail::is_result<Next>::value, "and_then must return a brasa::err::Result");
            static_assert(WidensTo<Spec, typename Next::error_spec>, "and_then must keep or widen the error spec");
            if (m_has_value) {
                return std::invoke(std::forward<F>(next), std::move(m_storage.value));
            }
            return Next(Error<typename Next::error_spec>(std::move(m_storage.error)));
        }

        /// @brief Maps the success value. A failure is passed through without calling map.
        /// @return `Result<U, Spec>` when map returns U, or `Status<Spec>` when map returns void.
        template<typename F>
        [[nodiscard]] auto transform(F&& map) && {
            using Mapped = std::invoke_result_t<F, T&&>;
            if constexpr (std::is_void_v<Mapped>) {
                if (m_has_value) {
                    std::invoke(std::forward<F>(map), std::move(m_storage.value));
                    return Status<Spec>();
                }
                return Status<Spec>(std::move(m_storage.error));
            } else {
                using Next = Result<std::remove_cvref_t<Mapped>, Spec>;
                if (m_has_value) {
                    return Next(std::in_place, std::invoke(std::forward<F>(map), std::move(m_storage.value)));
                }
                return Next(std::move(m_storage.error));
            }
        }

        /// @brief Calls recover with the error. A success skips recover and is moved into recover's Result type.
        /// @note recover keeps the value type but may return another error specification.
        template<typename F>
        [[nodiscard]] auto or_else(F&& recover) && {
            using Next = std::remove_cvref_t<std::invoke_result_t<F, Error<Spec>&&>>;
            static_assert(detail::is_result<Next>::value, "or_else must return a brasa::err::Result");
            static_assert(std::is_same_v<typename Next::value_type, T>, "or_else must keep the value type");
            if (m_has_value) {
                return Next(std::in_place, std::move(m_storage.value));
            }
            return std::invoke(std::forward<F>(recover), std::move(m_storage.error));
        }

        /// @brief Maps the error to another Error, whose specification the result takes. A success is passed through.
        /// @note Unlike `or_else()`, it never turns a failure into a success.
        template<typename F>
        [[nodiscard]] auto transform_error(F&& map) && {
            using Mapped = std::remove_cvref_t<std::invoke_result_t<F, Error<Spec>&&>>;
            static_assert(detail::is_error<Mapped>::value, "transform_error must return a brasa::err::Error");
            using Next = Result<T, typename Mapped::error_spec>;
            if (m_has_value) {
                return Next(std::in_place, std::move(m_storage.value));
            }
            return Next(std::invoke(std::forward<F>(map), std::move(m_storage.error)));
        }

        /// @brief Marks the result as deliberately unused. Nothing is reported, and the payload lives until normal destruction.
        void ignore() && noexcept {}

    private:
        bool m_has_value;
        Storage m_storage;
    };

    /// @brief Stores success without a value, or an owned failure. Default construction is success.
    ///
    /// Same contract as the primary Result, except that success callbacks take no arguments.
    template<typename Spec>
    class Result<void, Spec> {
        static_assert(ErrorSpec<Spec>, "Status requires an error domain or Group");

        union Storage {
            char success;
            Error<Spec> error;

            Storage() noexcept {}
            ~Storage() {}
        };

    public:
        using value_type = void;
        using error_spec = Spec;

        Result() noexcept : has_value_(true) { std::construct_at(&storage_.success, 0); }

        template<typename Other>
            requires WidensTo<Other, Spec>
        Result(Error<Other>&& error) noexcept : has_value_(false) {
            std::construct_at(&storage_.error, std::move(error));
        }

        Result(Result&& other) noexcept : has_value_(other.has_value_) {
            if (has_value_) {
                std::construct_at(&storage_.success, 0);
            } else {
                std::construct_at(&storage_.error, std::move(other.storage_.error));
            }
        }

        /// @brief Widens the error specification; success or failure is kept.
        template<typename Other>
            requires (!std::is_same_v<Other, Spec> && WidensTo<Other, Spec>)
        Result(Result<void, Other>&& other) noexcept : has_value_(other.has_value()) {
            if (has_value_) {
                std::construct_at(&storage_.success, 0);
            } else {
                std::construct_at(&storage_.error, std::move(other).error());
            }
        }

        Result(const Result&) = delete;
        Result& operator=(const Result&) = delete;

        Result& operator=(Result&& other) noexcept {
            if (this == &other) {
                return *this;
            }
            if (has_value_ && other.has_value_) {
                return *this;
            }
            if (!has_value_ && !other.has_value_) {
                storage_.error = std::move(other.storage_.error);
            } else if (has_value_) {
                std::destroy_at(&storage_.success);
                std::construct_at(&storage_.error, std::move(other.storage_.error));
                has_value_ = false;
            } else {
                std::destroy_at(&storage_.error);
                std::construct_at(&storage_.success, 0);
                has_value_ = true;
            }
            return *this;
        }

        ~Result() {
            if (!has_value_) {
                std::destroy_at(&storage_.error);
            }
        }

        [[nodiscard]] bool has_value() const noexcept { return has_value_; }
        [[nodiscard]] explicit operator bool() const noexcept { return has_value_; }

        /// @brief Does nothing, even on failure. It exists so generic code can treat Result and Status alike.
        void assume_value() const noexcept {}

        /// @brief Borrows the active error after the caller has checked has_value().
        /// @pre `has_value()` is false; otherwise the behavior is undefined.
        [[nodiscard]] Error<Spec>& assume_error() & noexcept { return storage_.error; }

        /// @brief Borrows the active error after the caller has checked has_value().
        /// @pre `has_value()` is false; otherwise the behavior is undefined.
        [[nodiscard]] const Error<Spec>& assume_error() const& noexcept { return storage_.error; }

        /// @brief Borrows the active error after the caller has checked has_value().
        /// @pre `has_value()` is false; otherwise the behavior is undefined.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] Error<Spec>&& assume_error() && noexcept { return std::move(storage_.error); }

        /// @brief Borrows the active error after the caller has checked has_value().
        /// @pre `has_value()` is false; otherwise the behavior is undefined.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] const Error<Spec>&& assume_error() const&& noexcept { return std::move(storage_.error); }

        /// @brief Checks for success.
        /// @warning Aborts the process on failure. Use `unwrap()` to have the error printed.
        void value() const noexcept {
            if (!has_value_) {
                detail::bad_result_access();
            }
        }

        /// @brief Checks the active alternative before borrowing the error.
        /// @warning Aborts the process on success.
        [[nodiscard]] Error<Spec>& error() & noexcept {
            if (has_value_) {
                detail::bad_result_access();
            }
            return storage_.error;
        }

        /// @brief Checks the active alternative before borrowing the error.
        /// @warning Aborts the process on success.
        [[nodiscard]] const Error<Spec>& error() const& noexcept {
            if (has_value_) {
                detail::bad_result_access();
            }
            return storage_.error;
        }

        /// @brief Checks the active alternative before borrowing the error.
        /// @warning Aborts the process on success.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] Error<Spec>&& error() && noexcept {
            if (has_value_) {
                detail::bad_result_access();
            }
            return std::move(storage_.error);
        }

        /// @brief Checks the active alternative before borrowing the error.
        /// @warning Aborts the process on success.
        /// @note Does not move anything; the caller does.
        [[nodiscard]] const Error<Spec>&& error() const&& noexcept {
            if (has_value_) {
                detail::bad_result_access();
            }
            return std::move(storage_.error);
        }

        /// @brief Checks for success, for callers that treat failure as a bug.
        /// @warning On failure, raises an `UnhandledError` fault when `has_faults()` is true; otherwise prints the error and aborts.
        void unwrap(std::source_location site = std::source_location::current()) && {
            if (has_value_) {
                return;
            }
            detail::raise_failed_unwrap(detail::ErrorAccess::record(std::move(storage_.error)), site);
        }

        /// @brief Unwraps with an expectation note attached on failure.
        /// @param note Added to the error as the `expect` field, only on failure.
        void expect(std::string_view note, std::source_location site = std::source_location::current()) && {
            if (has_value_) {
                return;
            }
            auto& failure = storage_.error;
            detail::add_expect_note(detail::ErrorAccess::record(failure), note);
            detail::raise_failed_unwrap(detail::ErrorAccess::record(std::move(failure)), site);
        }

        /// @brief Calls next on success. A failure skips next and is moved into next's Result type.
        template<typename F>
        [[nodiscard]] auto and_then(F&& next) && {
            using Next = std::remove_cvref_t<std::invoke_result_t<F>>;
            static_assert(detail::is_result<Next>::value, "and_then must return a brasa::err::Result");
            static_assert(
                WidensTo<Spec, typename Next::error_spec>, "and_then must keep or widen the error spec");
            if (has_value_) {
                return std::invoke(std::forward<F>(next));
            }
            return Next(Error<typename Next::error_spec>(std::move(storage_.error)));
        }

        /// @brief Calls map on success, and its return value becomes the success value. A failure is passed through.
        /// @return `Result<U, Spec>` when map returns U, or `Status<Spec>` when map returns void.
        template<typename F>
        [[nodiscard]] auto transform(F&& map) && {
            using Mapped = std::invoke_result_t<F>;
            if constexpr (std::is_void_v<Mapped>) {
                if (has_value_) {
                    std::invoke(std::forward<F>(map));
                    return Status<Spec>();
                }
                return Status<Spec>(std::move(storage_.error));
            } else {
                using Next = Result<std::remove_cvref_t<Mapped>, Spec>;
                if (has_value_) {
                    return Next(std::in_place, std::invoke(std::forward<F>(map)));
                }
                return Next(std::move(storage_.error));
            }
        }

        /// @brief Calls recover with the error. A success skips recover.
        /// @note recover must return a Status, which may use another error specification.
        template<typename F>
        [[nodiscard]] auto or_else(F&& recover) && {
            using Next = std::remove_cvref_t<std::invoke_result_t<F, Error<Spec>&&>>;
            static_assert(detail::is_result<Next>::value, "or_else must return a brasa::err::Result");
            static_assert(std::is_void_v<typename Next::value_type>, "or_else must keep the value type");
            if (has_value_) {
                return Next();
            }
            return std::invoke(std::forward<F>(recover), std::move(storage_.error));
        }

        /// @brief Maps the error to another Error, whose specification the status takes. A success is passed through.
        /// @note Unlike `or_else()`, it never turns a failure into a success.
        template<typename F>
        [[nodiscard]] auto transform_error(F&& map) && {
            using Mapped = std::remove_cvref_t<std::invoke_result_t<F, Error<Spec>&&>>;
            static_assert(detail::is_error<Mapped>::value, "transform_error must return a brasa::err::Error");
            using Next = Status<typename Mapped::error_spec>;
            if (has_value_) {
                return Next();
            }
            return Next(std::invoke(std::forward<F>(map), std::move(storage_.error)));
        }

        /// @brief Marks the status as deliberately unused. Nothing is reported, and an error lives until normal destruction.
        void ignore() && noexcept {}

    private:
        bool has_value_;
        Storage storage_;
    };
}
