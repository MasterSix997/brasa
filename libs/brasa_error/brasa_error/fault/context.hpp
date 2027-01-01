#pragma once

/**
 * @file context.hpp
 * @brief Names scopes in the current thread's report context. Scopes that reports show as a path, such as `App > Editor > Script:player.lua`.
 */

#include <brasa_core/optional.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/export.h>
#include <brasa_error/fault/fault.hpp>
#include <brasa_error/fault/policy.hpp>

#include <cstdint>

namespace brasa::err {
    namespace detail {
        /// @brief One entry of the context stack. It lives on the stack of whoever opened it, so opening never allocates.
        struct ContextFrame {
            StringView name;
            /// @brief Empty for a frame that only names its part of the path.
            Optional<ContainmentScope> contains = none;
            const FaultPolicy* policy = nullptr;
            /// @brief Reports and faults raised while this frame was open, in its own body or deeper.
            std::uint32_t contamination = 0;
            ContextFrame* parent = nullptr;
        };

        BRASA_ERROR_API void push_frame(ContextFrame& frame) noexcept;
        BRASA_ERROR_API void pop_frame(const ContextFrame& frame) noexcept;
        [[nodiscard]] BRASA_ERROR_API ContextFrame* top_frame() noexcept;
    }

    /// @brief Names a part of the current thread's work in reports, until the end of the enclosing block.
    ///
    /// @code
    /// err::ContextScope scope("LoadLevel");
    /// @endcode
    ///
    /// @warning `name` must outlive the scope. Scopes must close in the reverse order they were opened, which RAII gives.
    class ContextScope {
    public:
        explicit ContextScope(StringView name) noexcept : m_frame{.name = name} { detail::push_frame(m_frame); }
        ~ContextScope() { detail::pop_frame(m_frame); }

        ContextScope(const ContextScope&) = delete;
        ContextScope& operator=(const ContextScope&) = delete;

    private:
        detail::ContextFrame m_frame;
    };

    /// @brief The names of the current thread's open scopes and units, outermost first, joined by ` > `.
    [[nodiscard]] BRASA_ERROR_API String context_path();
}
