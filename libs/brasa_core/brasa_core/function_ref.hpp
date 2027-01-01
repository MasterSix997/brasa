#pragma once

#include <brasa_core/failure.hpp>
#include <brasa_core/type/detail/callable.hpp>

#include <type_traits>
#include <utility>

namespace brasa {
    template<typename Signature>
    class FunctionRef;

    /// @brief Refers to a function or function object without owning it.
    ///
    /// Use it for a parameter that is called only before the function returns, such as a predicate or a visitor.
    /// The function that receives it does not need to be a template. To store a callable, use `Callback`.
    ///
    /// Functions, lambdas and other function objects convert to a `FunctionRef` implicitly.
    /// They must accept `Args` and return a value that converts to `R`. If `R` is `void`, the returned value is ignored.
    /// If `R` is a reference, they must also return a reference, because a converted value would be a temporary.
    ///
    /// The conversion never allocates. Copying a `FunctionRef` does not copy the function object.
    ///
    /// @pre If it refers to a function object, the object stays valid and at the same address while the `FunctionRef` is used.
    /// @warning A `FunctionRef` of a temporary lambda is valid only until the end of the full expression.
    /// It can be passed as an argument, but must not be stored.
    template<typename R, typename... Args>
    class FunctionRef<R(Args...)> {
    public:
        /// @brief Refers to `callable` without copying it, unless it is a function pointer.
        ///
        /// A function pointer is copied, so the original pointer can change or be destroyed while the `FunctionRef` is used.
        ///
        /// @pre If `callable` is a function pointer, it is not null.
        template<typename Callable>
            requires(!std::is_same_v<std::remove_cvref_t<Callable>, FunctionRef> && detail::CallableAs<Callable, R, Args...>)
        FunctionRef(Callable&& callable) noexcept {
            using Function = std::decay_t<Callable>;
            if constexpr (std::is_pointer_v<Function>) {
                const Function function = callable;
                BRASA_PRECONDITION(function != nullptr, "FunctionRef of a null function");
                m_target.function = reinterpret_cast<void (*)()>(function);
                m_thunk = call_function<Function>;
            } else {
                m_target.object = const_cast<void*>(static_cast<const volatile void*>(__builtin_addressof(callable)));
                m_thunk = call_object<std::remove_reference_t<Callable>>;
            }
        }

        R operator()(Args... args) const { return m_thunk(m_target, std::forward<Args>(args)...); }

    private:
        union Target {
            void* object;
            void (*function)();
        };

        template<typename Function>
        static R call_function(Target target, Args... args) {
            // SAFETY: the constructor stored a `Function` and selected this thunk for it.
            return static_cast<R>(reinterpret_cast<Function>(target.function)(std::forward<Args>(args)...));
        }

        template<typename Object>
        static R call_object(Target target, Args... args) {
            // SAFETY: the constructor stored the address of an `Object` and selected this thunk for it.
            return static_cast<R>((*static_cast<Object*>(target.object))(std::forward<Args>(args)...));
        }

        Target m_target;
        R (*m_thunk)(Target target, Args... args);
    };
}
