#pragma once

#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/failure.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/create.hpp>
#include <brasa_core/memory/detail/bytes.hpp>
#include <brasa_core/type/detail/callable.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <new>
#include <type_traits>
#include <utility>

namespace brasa {
    namespace detail {
        /// Tells whether `Callback` stores a copy of the callable in the bytes of the `context` pointer, without allocating.
        ///
        /// Each call uses a new copy of those bytes.
        /// This is therefore false for a callable that changes its own state, such as a `mutable` lambda.
        template<typename Callable, typename R, typename... Args>
        inline constexpr bool FITS_IN_CONTEXT = sizeof(Callable) <= sizeof(void*)
            && alignof(Callable) <= alignof(void*)
            && std::is_trivially_copyable_v<Callable>
            && CallableAs<const Callable, R, Args...>;

        /// Holds a callable that does not fit in the `context` pointer, with the allocator that frees it.
        template<typename Callable>
        struct CallbackBlock {
            template<typename Source>
            CallbackBlock(memory::Allocator* block_allocator, Source&& source) noexcept(std::is_nothrow_constructible_v<Callable, Source&&>)
                : allocator(block_allocator)
                , callable(std::forward<Source>(source)) {}

            memory::Allocator* allocator;
            Callable callable;
        };
    }

    template<typename Signature>
    class Callback;

    /// @brief Owns a callable, to be stored and called later.
    ///
    /// Create one with `from()`, or from a function that receives a `context` pointer, as callbacks written in C do.
    /// For a parameter that is used only during the call, prefer `FunctionRef`, which never allocates.
    ///
    /// A default-constructed `Callback` is empty. Moving a `Callback` leaves the source empty.
    /// Calling a `const Callback` can still change the state of the callable, as with a `mutable` lambda.
    ///
    /// There is no C type for `Callback`, because C needs a different struct for each signature.
    /// A C API declares its own struct with `invoke`, `context` and `destroy`, in this order, which has the same layout as `Parts`.
    template<typename R, typename... Args>
    class Callback<R(Args...)> {
    public:
        /// @brief Holds the members of a `Callback` without owning the context.
        ///
        /// `invoke` receives `context` as its last argument. `destroy` frees `context`, and is null if there is nothing to free.
        /// If `invoke` is null, the `Callback` is empty.
        struct Parts {
            R (*invoke)(Args..., void* context) = nullptr;
            void* context = nullptr;
            void (*destroy)(void* context) = nullptr;
        };

        Callback() noexcept = default;

        /// @brief Creates a `Callback` from a function and the `context` passed to it.
        ///
        /// @param invoke The function to call. It receives `context` as its last argument.
        /// @param context Passed to `invoke` and `destroy`. Can be null.
        /// @param destroy Frees `context`. Called once, when the `Callback` is destroyed or another one is assigned to it.
        /// If null, the `Callback` does not own `context`.
        /// @pre `invoke` is not null.
        /// @pre If `destroy` is null, `context` stays valid while the `Callback` is used.
        explicit Callback(R (*invoke)(Args..., void* context), void* context = nullptr, void (*destroy)(void* context) = nullptr) noexcept
            : m_parts{invoke, context, destroy} {
            BRASA_PRECONDITION(invoke != nullptr, "Callback of a null function");
        }

        Callback(Callback&& other) noexcept
            : m_parts(other.release()) {}

        Callback& operator=(Callback&& other) noexcept {
            Callback taken(std::move(other));
            std::swap(m_parts, taken.m_parts);
            return *this;
        }

        ~Callback() {
            if (m_parts.destroy != nullptr)
                m_parts.destroy(m_parts.context);
        }

        /// @brief Creates a `Callback` that stores `callable`.
        ///
        /// Functions and small lambdas, such as one that captures nothing or a single pointer or reference, are stored without allocating.
        /// This applies to any trivially copyable object that is no larger than a pointer and has a `const` call operator.
        /// All other objects, including `mutable` lambdas, are stored in a block of memory from `allocator`.
        ///
        /// If an object has both a `const` and a non-`const` call operator, the `const` one is called.
        ///
        /// If the allocation fails, reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
        /// If copying or moving `callable` throws, frees the memory and lets the exception propagate.
        ///
        /// @param callable A function or function object that accepts `Args` and returns a value that converts to `R`.
        /// If `R` is a reference, `callable` must also return a reference, because a converted value would be a temporary.
        /// It is copied if it is an lvalue, or moved if it is an rvalue.
        /// @param allocator Allocates the block, if one is needed. If null, the default allocator is used.
        /// @pre `allocator` outlives the stored object, even if the `Callback` is moved or released.
        /// @pre If `callable` is a function pointer, it is not null.
        /// @warning Objects that a lambda captures by reference must stay valid while the `Callback` is used.
        template<typename Callable>
            requires detail::CallableAs<std::decay_t<Callable>, R, Args...>
        [[nodiscard]] static Callback from(Callable&& callable, memory::Allocator* allocator = nullptr) {
            using Object = std::decay_t<Callable>;
            if constexpr (detail::FITS_IN_CONTEXT<Object, R, Args...>) {
                const Object object = std::forward<Callable>(callable);
                if constexpr (std::is_pointer_v<Object>)
                    BRASA_PRECONDITION(object != nullptr, "Callback of a null function");

                void* context = nullptr;
                // SAFETY: `Object` is trivially copyable and fits in the pointer.
                detail::copy_bytes(&context, __builtin_addressof(object), sizeof(Object));
                return Callback(call_stored<Object>, context);
            } else {
                using Block = detail::CallbackBlock<Object>;
                return Callback(
                    call_block<Object>,
                    memory::create<Block>(allocator, allocator, std::forward<Callable>(callable)),
                    destroy_block<Object>
                );
            }
        }

        /// @pre The `Callback` is not empty.
        R operator()(Args... args) const {
            BRASA_PRECONDITION(m_parts.invoke != nullptr, "Callback is empty");
            return m_parts.invoke(std::forward<Args>(args)..., m_parts.context);
        }

        [[nodiscard]] explicit operator bool() const noexcept { return m_parts.invoke != nullptr; }

        /// @brief Returns the members without destroying `context` and leaves the `Callback` empty.
        ///
        /// Use it to pass the function to an API that stores the members itself, such as one written in C.
        /// `context` then belongs to the caller, who must pass it to `destroy` once, unless `destroy` is null.
        ///
        /// @return `Parts` with null members if the `Callback` was already empty.
        [[nodiscard]] Parts release() noexcept { return std::exchange(m_parts, Parts{}); }

    private:
        template<typename Object>
        static R call_stored(Args... args, void* context) {
            alignas(Object) unsigned char bytes[sizeof(Object)];
            detail::copy_bytes(bytes, &context, sizeof(Object));
            // SAFETY: `from()` stored the bytes of an `Object` in `context`, and copying them creates the object in `bytes`.
            const Object& object = *std::launder(reinterpret_cast<const Object*>(bytes));
            return static_cast<R>(object(std::forward<Args>(args)...));
        }

        template<typename Object>
        static R call_block(Args... args, void* context) {
            // The `const` call operator is preferred, as in `call_stored()`, so that the size of the object does not change which one runs.
            using Target = std::conditional_t<detail::CallableAs<const Object, R, Args...>, const Object, Object>;
            // SAFETY: `from()` created the block and selected this function for it.
            Target& object = static_cast<detail::CallbackBlock<Object>*>(context)->callable;
            return static_cast<R>(object(std::forward<Args>(args)...));
        }

        template<typename Object>
        static void destroy_block(void* context) {
            // SAFETY: `from()` created the block with the allocator stored in it, and the context is destroyed only once.
            auto* const block = static_cast<detail::CallbackBlock<Object>*>(context);
            memory::destroy(block->allocator, block);
        }

        Parts m_parts;
    };

    template<typename Signature>
    struct is_trivially_relocatable<Callback<Signature>> : std::true_type {};

    template<typename Signature>
    struct is_zero_constructible<Callback<Signature>> : std::true_type {};
}
