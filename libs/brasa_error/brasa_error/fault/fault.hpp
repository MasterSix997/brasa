#pragma once

/**
 * @file fault.hpp
 * @brief Carries broken assumptions to an execution unit that can contain them.
 */

#if !defined(BRASA_ERROR_FAULT)
#error "brasa_error was built without the error_fault feature"
#endif

#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/detail/domain.hpp>
#include <brasa_error/detail/error.hpp>
#include <brasa_error/detail/error_view.hpp>
#include <brasa_error/detail/record.hpp>
#include <brasa_error/export.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <source_location>
#include <utility>

namespace brasa::err {
    /// @brief How far a fault must unwind before something may contain it. Process is never contained.
    enum class ContainmentScope : std::uint8_t { Unit = 1, Domain, Process };

    /// @brief Why a fault was raised. It also names the fault in reports and is the error domain returned by `guard`.
    enum class FaultKind : std::uint8_t {
        Precondition,
        Postcondition,
        Invariant,
        Unreachable,
        DebugCheck,
        Integrity,
        UnhandledError,
        Raised,
        Panic,
    };

    template<>
    struct domain_traits<FaultKind> {
        static constexpr StringView stable_key = "brasa.error.fault_kind";
    };

    /// @brief Error domain of the message given to `panic`.
    enum class FaultCode : std::uint8_t { Panic };

    template<>
    struct domain_traits<FaultCode> {
        static constexpr StringView stable_key = "brasa.error.fault_code";
    };

    /// @brief The smallest scope a fault of this kind may be contained at.
    [[nodiscard]] constexpr ContainmentScope default_min_scope(FaultKind kind) noexcept {
        switch (kind) {
            case FaultKind::Invariant:
            case FaultKind::Unreachable:
                return ContainmentScope::Domain;
            case FaultKind::Integrity:
            case FaultKind::Panic:
                return ContainmentScope::Process;
            default:
                return ContainmentScope::Unit;
        }
    }

    /// @brief Reports whether faults can unwind to an execution unit in this build.
    /// @note Without exceptions, faults abort instead of unwinding. Integrity keeps its restricted path.
    [[nodiscard]] BRASA_ERROR_API bool fault_containment_available() noexcept;

    /// @brief A raised violation, owning the error that describes it.
    ///
    /// Faults are move-only. A fault carries no action: whether it is reported or escalated is decided where it is raised.
    class BRASA_ERROR_API Fault {
    public:
        /// @brief Creates a fault whose minimum scope is the default of its kind.
        /// @note Raw stack frames are captured here, in every build profile.
        template<typename Spec>
        Fault(FaultKind kind, Error<Spec>&& error, std::source_location raised_at = std::source_location::current()) noexcept
            : Fault(kind, detail::ErrorAccess::record(std::move(error)), default_min_scope(kind), raised_at) {}

        /// @brief Creates a fault that needs at least `min_scope`. A scope below the default of the kind is raised to it.
        /// @note Raw stack frames are captured here, in every build profile.
        template<typename Spec>
        Fault(
            FaultKind kind,
            Error<Spec>&& error,
            ContainmentScope min_scope,
            std::source_location raised_at = std::source_location::current()
        ) noexcept
            : Fault(kind, detail::ErrorAccess::record(std::move(error)), min_scope, raised_at) {}

        /// @brief Creates a fault from a type-erased error, as `unwrap()` does.
        Fault(FaultKind kind, detail::ErrorRecord&& error, ContainmentScope min_scope, std::source_location raised_at) noexcept;

        Fault(Fault&&) noexcept = default;
        Fault& operator=(Fault&&) noexcept = default;
        Fault(const Fault&) = delete;
        Fault& operator=(const Fault&) = delete;

        [[nodiscard]] FaultKind kind() const noexcept { return m_kind; }
        [[nodiscard]] ContainmentScope min_scope() const noexcept { return m_min_scope; }
        [[nodiscard]] std::source_location raised_at() const noexcept { return m_raised_at; }

        /// @brief The error that describes the fault, with its whole cause chain.
        /// @note The view is valid while this fault is alive and not moved from.
        [[nodiscard]] ErrorView error() const noexcept { return ErrorView(m_error); }

        /// @brief Return addresses captured when the fault was created, not yet resolved to symbols.
        /// @note Empty for Integrity, whose restricted path does not unwind the stack.
        [[nodiscard]] Span<const std::uintptr_t> raw_frames() const noexcept {
            return Span<const std::uintptr_t>(m_frames.data(), m_frame_count);
        }

        /// @brief Raises the minimum scope to `scope`. A lower scope changes nothing.
        void escalate(ContainmentScope scope) noexcept;

        /// @brief Turns the fault into an error of domain FaultKind whose cause is the fault's error.
        /// @note The error's origin is where the fault was raised. The scope and the raw frames are dropped.
        [[nodiscard]] Error<FaultKind> into_error() &&;

    private:
        static constexpr std::size_t MAX_FRAMES = 32;

        FaultKind m_kind;
        ContainmentScope m_min_scope;
        std::uint8_t m_frame_count = 0;
        std::source_location m_raised_at;
        detail::ErrorRecord m_error;
        std::array<std::uintptr_t, MAX_FRAMES> m_frames{};
    };

    /// @brief Describes the fault kind, raise site and underlying error.
    [[nodiscard]] BRASA_ERROR_API String describe(const Fault& fault);
}
