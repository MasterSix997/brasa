#pragma once

/**
 * @file policy.hpp
 * @brief Selects report and fault handling before diagnostic formatting.
 */

#include <brasa_core/optional.hpp>
#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/record.hpp>
#include <brasa_error/export.h>
#include <brasa_error/fault/fault.hpp>

#include <cstdint>

namespace brasa::err {
    /// @brief What a policy is asked about: a fault being raised, or a call to `report`.
    struct PolicyQuery {
        /// @brief Empty for a `report`.
        Optional<FaultKind> fault = none;
        /// @brief The fault's own minimum. Unit for a `report`.
        ContainmentScope min_scope = ContainmentScope::Unit;
        std::uint64_t domain = 0;
        std::uint32_t code = 0;
        /// @brief Records the fault's raise site, or the error's origin for a report.
        Origin site{};

        template<ErrorDomain E>
        [[nodiscard]] bool is(E value) const noexcept {
            return domain == domain_id<E>() && code == static_cast<std::uint32_t>(value);
        }
    };

    struct Resolution {
        /// @brief Scope the fault needs. Anything below the fault's minimum is ignored, so a policy can only escalate.
        ContainmentScope required = ContainmentScope::Unit;
        bool report = true;
        /// @brief Stops in the debugger, when one is attached, after the report is written.
        bool debug_break = false;
    };

    /// @brief Decides what faults and reports do: how far a fault unwinds, whether it is written, whether it stops the debugger.
    ///
    /// The innermost unit with a policy decides. Otherwise the process policy, or default_resolution, decides.
    /// An application expresses its own modes, such as an editor or a dedicated server, as policies.
    /// @note Integrity faults bypass policies and sinks and use the restricted abort path.
    /// @note Thread safety: resolve may run concurrently. Mutable policy state requires synchronization.
    class FaultPolicy {
    public:
        virtual ~FaultPolicy() = default;

        /// @brief Called with the context stack intact, before anything is formatted, so it must be cheap.
        /// @warning Must not raise or report.
        [[nodiscard]] virtual Resolution resolve(const PolicyQuery& query) const noexcept = 0;
    };

    /// @brief Installs the policy used outside any unit with its own. Null goes back to `default_resolution`.
    /// @warning The policy must outlive every fault and report that may use it. Meant to be set once, at the process boundary.
    BRASA_ERROR_API void set_process_policy(const FaultPolicy* policy) noexcept;
    [[nodiscard]] BRASA_ERROR_API const FaultPolicy* process_policy() noexcept;

    /// @brief Writes every report and fault, and contains each fault at its own minimum, without escalating.
    /// @note Faults break into the debugger when one is attached; reports do not. Custom policies may start from it.
    [[nodiscard]] BRASA_ERROR_API Resolution default_resolution(const PolicyQuery& query) noexcept;
}
