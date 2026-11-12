#pragma once

/**
 * @file run_main.hpp
 * @brief Runs the main body under a process policy and reports escaping exceptions.
 */

#include <brasa_error/crash/crash.hpp>
#include <brasa_error/export.h>
#include <brasa_error/fault/policy.hpp>

#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <type_traits>

namespace brasa::err {
    enum class MainCode : std::uint8_t { UncaughtException };

    namespace detail {
        [[nodiscard]] BRASA_ERROR_API int run_main(int (*body)(void*), void* state, const FaultPolicy* policy);
    }

    /// @brief Runs the program body as the root of the context, under the given process policy.
    ///
    /// An exception that escapes body becomes a Panic fault, so it is reported, reaches the crash callback and aborts the process.
    /// Faults keep their normal resolution.
    ///
    /// @code
    /// int main(int argc, char** argv) {
    ///     err::crash::install({.on_crash = write_crash_marker});
    ///     return err::run_main([&] { return game_main(argc, argv); });
    /// }
    /// @endcode
    ///
    /// @param body Runs once on the calling thread with no arguments.
    /// @param policy Installed when non-null. It remains installed after return and must outlive every report and fault that uses it.
    /// @return What body returns, or 0 for a body that returns void.
    /// @note Non-fault exceptions become Panic faults with a FaultCode::Panic error.
    template<typename F>
        requires std::invocable<F&> && (std::is_void_v<std::invoke_result_t<F&>> || std::convertible_to<std::invoke_result_t<F&>, int>)
    int run_main(F&& body, const FaultPolicy* policy = nullptr) {
        auto adapter = [&]() -> decltype(auto) { return std::invoke(body); };
        using Body = decltype(adapter);
        void* state = std::addressof(adapter);
        const auto call = [](void* erased) -> int {
            // SAFETY: erased points to the body borrowed for this synchronous run_main call.
            Body& function = *static_cast<Body*>(erased);
            if constexpr (std::is_void_v<std::invoke_result_t<F&>>) {
                std::invoke(function);
                return 0;
            } else {
                return static_cast<int>(std::invoke(function));
            }
        };
        return detail::run_main(call, state, policy);
    }
}
