#pragma once

#include <type_traits>

namespace brasa::detail {
    /// False if `R` is a reference and `Result` would convert to it through a temporary, which would leave the reference dangling.
    template<typename Result, typename R>
    inline constexpr bool RETURNS_SAFELY = !std::is_reference_v<R>
        || (std::is_reference_v<Result> && std::is_convertible_v<std::remove_reference_t<Result>*, std::remove_reference_t<R>*>);

    /// Accepts a type that can be called as `callable(args...)` and whose result converts to `R`. Any result is accepted if `R` is `void`.
    ///
    /// Pointers to members are rejected, because that syntax does not call them.
    template<typename Callable, typename R, typename... Args>
    concept CallableAs = std::is_invocable_r_v<R, Callable&, Args...>
        && !std::is_member_pointer_v<std::remove_cvref_t<Callable>>
        && RETURNS_SAFELY<std::invoke_result_t<Callable&, Args...>, R>;
}
