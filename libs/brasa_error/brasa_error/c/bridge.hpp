#pragma once

#include <brasa_error/c/error.h>
#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/error.hpp>
#include <brasa_error/detail/error_view.hpp>
#include <brasa_error/detail/record.hpp>
#include <brasa_error/result.hpp>

#if defined(BRASA_ERROR_FAULT)
#include <brasa_error/fault/unit.hpp>
#endif

#include <concepts>
#include <cstdint>
#include <functional>
#include <type_traits>
#include <utility>

namespace brasa::err::c {
    /// @brief Transfers the failure and its payload to C without allocating.
    template<typename Spec>
    [[nodiscard]] brasa_error release(Error<Spec>&& error) noexcept {
        auto& record = detail::ErrorAccess::record(error);
        brasa_error out = static_cast<const brasa_error&>(record);
        record.data.details = nullptr;
        return out;
    }

    /// @brief Transfers a failure, or returns a zeroed C error on success.
    template<typename Spec>
    [[nodiscard]] brasa_error from_status(Status<Spec>&& status) noexcept {
        if (!status.has_value())
            return release(std::move(status).assume_error());

        return {};
    }

    /// @brief Invokes write with the moved value only on success, otherwise transfers the failure to C.
    /// @warning An exception or fault leaving write terminates the process.
    template<typename T, typename Spec, typename Write>
    [[nodiscard]] brasa_error from_result(Result<T, Spec>&& result, Write&& write) noexcept {
        if (!result.has_value())
            return release(std::move(result).assume_error());

        std::invoke(std::forward<Write>(write), std::move(result).assume_value());
        return {};
    }

    /// @brief Borrows the C error until it is reset or taken. Success yields zero identity and empty diagnostic fields.
    [[nodiscard]] inline ErrorView view(const brasa_error& error) noexcept {
        return detail::ErrorAccess::view(error);
    }

    /// @brief Returns a domain ID whose stable key makes it independent of compiler type names.
    template<ErrorDomain E>
    [[nodiscard]] consteval std::uint64_t exported_domain_id() {
        static_assert(detail::HasStableKey<E>, "C error domains require a stable_key");
        return domain_id<E>();
    }

#if defined(BRASA_ERROR_FAULT)
    /// @brief Contains faults as FaultKind errors, keeping their original error as a cause.
    /// @warning A fault requiring an outer unit or any other escaping exception terminates at this boundary.
    template<typename F>
        requires std::invocable<F&> && std::is_void_v<std::invoke_result_t<F&>>
    [[nodiscard]] brasa_error guard(const UnitOptions& options, F&& body) noexcept {
        return from_status(err::guard(options, std::forward<F>(body)));
    }
#endif
}
