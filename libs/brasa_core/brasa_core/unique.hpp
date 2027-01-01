#pragma once

#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/failure.hpp>
#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/create.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <type_traits>
#include <utility>

namespace brasa {
    template<typename T>
    class Unique;

    /// @brief Creates an object owned by a `Unique`, using a chosen allocator.
    ///
    /// If the allocation fails, reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    /// If the constructor throws, frees the memory and lets the exception propagate.
    ///
    /// @param allocator Allocates and later frees the object. If null, the default allocator is used.
    /// @param args Arguments forwarded to the constructor of `T`.
    /// @pre `allocator` outlives the object, even if the object is moved to another `Unique` or released.
    template<typename T, typename... Args>
    [[nodiscard]] Unique<T> make_unique_in(memory::Allocator* allocator, Args&&... args);

    /// @brief Owns an object and destroys it with the allocator that created it.
    ///
    /// Create one with `make_unique()` or `make_unique_in()`. A default-constructed `Unique` is empty.
    /// Moving a `Unique` transfers the object together with its allocator and leaves the source empty. The object keeps its address.
    ///
    /// A `Unique<Derived>` does not convert to `Unique<Base>`.
    template<typename T>
    class Unique {
    public:
        Unique() noexcept = default;

        Unique(Unique&& other) noexcept
            : m_pointer(other.release())
            , m_allocator(other.m_allocator) {}

        Unique& operator=(Unique&& other) noexcept {
            Unique taken(std::move(other));
            std::swap(m_pointer, taken.m_pointer);
            std::swap(m_allocator, taken.m_allocator);
            return *this;
        }

        ~Unique() { memory::destroy(m_allocator, m_pointer); }

        [[nodiscard]] T* get() const noexcept { return m_pointer; }

        /// @brief Returns the allocator of the object, or `nullptr` for the default allocator.
        ///
        /// `release()` does not change it, so it can be used to destroy the released object.
        [[nodiscard]] memory::Allocator* allocator() const noexcept { return m_allocator; }

        /// @pre The `Unique` is not empty.
        [[nodiscard]] T& operator*() const noexcept {
            BRASA_PRECONDITION(m_pointer != nullptr, "Unique holds no object");
            return *m_pointer;
        }

        /// @pre The `Unique` is not empty.
        [[nodiscard]] T* operator->() const noexcept {
            BRASA_PRECONDITION(m_pointer != nullptr, "Unique holds no object");
            return m_pointer;
        }

        [[nodiscard]] explicit operator bool() const noexcept { return m_pointer != nullptr; }

        /// @brief Returns the object without destroying it and leaves the `Unique` empty.
        ///
        /// The object then belongs to the caller, who must destroy it with `memory::destroy()` and the allocator returned by `allocator()`.
        /// Get that allocator before assigning to the `Unique` or destroying it.
        ///
        /// @return `nullptr` if the `Unique` was already empty.
        [[nodiscard]] T* release() noexcept { return std::exchange(m_pointer, nullptr); }

    private:
        template<typename U, typename... Args>
        friend Unique<U> make_unique_in(memory::Allocator* allocator, Args&&... args);

        Unique(T* pointer, memory::Allocator* allocator) noexcept
            : m_pointer(pointer)
            , m_allocator(allocator) {}

        T* m_pointer = nullptr;
        memory::Allocator* m_allocator = nullptr;
    };

    template<typename T>
    struct is_trivially_relocatable<Unique<T>> : std::true_type {};

    template<typename T>
    struct is_zero_constructible<Unique<T>> : std::true_type {};

    template<typename T, typename... Args>
    [[nodiscard]] Unique<T> make_unique_in(memory::Allocator* allocator, Args&&... args) {
        return Unique<T>(memory::create<T>(allocator, std::forward<Args>(args)...), allocator);
    }

    /// @brief Creates an object owned by a `Unique`, using the default allocator.
    ///
    /// If the allocation fails, reports `FailureKind::OutOfMemory` through `fail()`, which does not return.
    /// If the constructor throws, frees the memory and lets the exception propagate.
    template<typename T, typename... Args>
    [[nodiscard]] Unique<T> make_unique(Args&&... args) {
        return make_unique_in<T>(nullptr, std::forward<Args>(args)...);
    }
}
