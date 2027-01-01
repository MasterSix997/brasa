#pragma once

/**
 * @file unit.hpp
 * @brief Contains faults at execution-unit boundaries with a declared scope.
 *
 * A unit is not a transaction and restores nothing.
 * Recovering, such as restarting a renderer or disabling a script, is up to the supervisor that opened the unit and reads its outcome.
 */

#include <brasa_core/optional.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/export.h>
#include <brasa_error/fault/context.hpp>
#include <brasa_error/fault/fault.hpp>
#include <brasa_error/fault/policy.hpp>
#include <brasa_error/result.hpp>

#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace brasa::err {
    struct UnitOptions {
        /// @brief Shown in context paths and reports. Must outlive the unit.
        StringView name;
        /// @brief The largest scope the unit contains. A Process fault is never contained, whatever this says.
        ContainmentScope contains = ContainmentScope::Unit;
        /// @brief Decides faults and reports inside the unit, unless a deeper unit has its own. Must outlive the unit.
        /// @note A different mode for part of the program, such as a play session inside an editor, is a unit with its own policy.
        const FaultPolicy* policy = nullptr;
    };

    /// @brief What happened inside a unit: the fault it contained, if any, and how many reports and faults it saw.
    class UnitOutcome {
    public:
        explicit UnitOutcome(std::uint32_t contamination = 0) noexcept : m_contamination(contamination) {}
        UnitOutcome(Fault&& fault, std::uint32_t contamination) noexcept : m_fault(std::move(fault)), m_contamination(contamination) {}

        [[nodiscard]] bool faulted() const noexcept { return m_fault.has_value(); }

        /// @brief Reports and faults raised inside the unit, including a fault it contained and those deeper units contained.
        [[nodiscard]] std::uint32_t contamination() const noexcept { return m_contamination; }
        [[nodiscard]] bool contaminated() const noexcept { return m_contamination != 0; }

        /// @return The contained fault, or null when the body returned normally.
        [[nodiscard]] Fault* fault() noexcept { return m_fault ? &*m_fault : nullptr; }

        /// @return The contained fault, or null when the body returned normally.
        [[nodiscard]] const Fault* fault() const noexcept { return m_fault ? &*m_fault : nullptr; }

    private:
        Optional<Fault> m_fault;
        std::uint32_t m_contamination;
    };

    namespace detail {
        [[nodiscard]] BRASA_ERROR_API UnitOutcome run_unit(const UnitOptions& options, void (*body)(void*), void* state);
    }

    /// @brief Runs body inside a unit that contains faults needing at most `options.contains`.
    ///
    /// A fault needing a larger scope passes through to an outer unit. Opening and closing a unit never allocates.
    ///
    /// @code
    /// auto outcome = err::execution_unit({.name = "Script:player.lua"}, [&] { run_script(script); });
    /// if (outcome.faulted())
    ///     disable(script);
    /// @endcode
    ///
    /// @note Exceptions that are not faults pass through untouched. Use `guard` for a body that returns a value.
    template<typename F>
        requires std::invocable<F&> && std::is_void_v<std::invoke_result_t<F&>>
    [[nodiscard]] UnitOutcome execution_unit(const UnitOptions& options, F&& body) {
        auto call = [&] { std::invoke(body); };
        using Body = decltype(call);
        void* state = std::addressof(call);
        return detail::run_unit(
            options,
            [](void* erased) {
                // SAFETY: run_unit invokes this callback synchronously with the address of the live Body passed above.
                std::invoke(*static_cast<Body*>(erased));
            },
            state
        );
    }

    /// @brief Same as `execution_unit`, for a body that returns a value. A contained fault becomes the error.
    /// @return `Result<R, FaultKind>`, or `Status<FaultKind>` when body returns void. See `Fault::into_error`.
    template<typename F>
        requires std::invocable<F&>
    [[nodiscard]] auto guard(const UnitOptions& options, F&& body) {
        using R = std::invoke_result_t<F&>;
        if constexpr (std::is_void_v<R>) {
            UnitOutcome outcome = execution_unit(options, body);
            if (Fault* fault = outcome.fault())
                return Status<FaultKind>(std::move(*fault).into_error());

            return Status<FaultKind>();
        } else {
            using Value = std::remove_cvref_t<R>;
            Optional<Value> value;
            UnitOutcome outcome = execution_unit(options, [&] { value.emplace(std::invoke(body)); });
            if (Fault* fault = outcome.fault())
                return Result<Value, FaultKind>(std::move(*fault).into_error());

            return Result<Value, FaultKind>(std::in_place, std::move(*value));
        }
    }
}
