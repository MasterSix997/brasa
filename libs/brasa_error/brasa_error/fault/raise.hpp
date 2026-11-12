#pragma once

/**
 * @file raise.hpp
 * @brief Raises faults that leave the current flow and unwind toward containment.
 *
 * Integrity bypasses policies and sinks and aborts through the restricted path.
 * Other raises ask the policy once and find the innermost unit able to contain the required scope.
 * A contained fault is reported, then unwinds to that unit. Only destructors run on the way.
 * Uncontained faults, Process faults, raises during unwinding and faults without exception support report and abort.
 */

#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/error.hpp>
#include <brasa_error/export.h>
#include <brasa_error/fault/fault.hpp>
#include <brasa_error/format.hpp>

#include <source_location>
#include <type_traits>
#include <utility>

namespace brasa::err {
    namespace detail {
        [[noreturn]] BRASA_ERROR_API void raise_fault(Fault&& fault);
    }

    /// @brief Raises a fault.
    /// @warning Never returns. A raise from a destructor during unwinding aborts the process.
    [[noreturn]] inline void raise(Fault&& fault) {
        detail::raise_fault(std::move(fault));
    }

    /// @brief Raises again a fault taken from a unit, needing at least `scope` this time.
    ///
    /// For a supervisor that caught a fault and decided it cannot contain it.
    ///
    /// @code
    /// if (auto* fault = outcome.fault())
    ///     err::raise(std::move(*fault), err::ContainmentScope::Domain);
    /// @endcode
    [[noreturn]] inline void raise(Fault&& fault, ContainmentScope scope) {
        fault.escalate(scope);
        detail::raise_fault(std::move(fault));
    }

    /// @brief Raises an error the current context cannot handle, as a fault of kind Raised.
    template<typename Spec>
    [[noreturn]] void raise(Error<Spec>&& error, std::source_location raised_at = std::source_location::current()) {
        detail::raise_fault(Fault(FaultKind::Raised, std::move(error), raised_at));
    }

    /// @brief Raises a fault of kind Raised from an error code.
    template<ErrorDomain Domain>
    [[noreturn]] void raise(Domain code, std::source_location raised_at = std::source_location::current()) {
        detail::raise_fault(Fault(FaultKind::Raised, Error<Domain>(code, raised_at), raised_at));
    }

    /// @brief Raises a fault of kind Raised from an error code and a formatted message.
    ///
    /// @code
    /// err::raise(AssetError::Corrupt, "mesh '{}' has {} invalid indices", path, count);
    /// @endcode
    template<ErrorDomain Domain, typename... Args>
    [[noreturn]] void raise(Domain code, detail::FormatWithOrigin<std::type_identity_t<Args>...> format, Args&&... args) {
        detail::raise_fault(Fault(FaultKind::Raised, fail(code, format, std::forward<Args>(args)...), format.origin));
    }

    /// @brief Raises a fault that no unit contains: it is reported and the process aborts.
    template<typename... Args>
    [[noreturn]] void panic(detail::FormatWithOrigin<std::type_identity_t<Args>...> format, Args&&... args) {
        detail::raise_fault(Fault(FaultKind::Panic, fail(FaultCode::Panic, format, std::forward<Args>(args)...), format.origin));
    }
}
