#pragma once

#include <brasa_core/container/element_ops.hpp>
#include <brasa_core/failure.hpp>
#include <brasa_core/memory/detail/bytes.hpp>
#include <brasa_core/span.hpp>
#include <brasa_core/type/relocatable.hpp>

#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

namespace brasa::detail {
    /// Holds an object that will be moved into a vector as bytes. The vector destroys it later, so its destructor does not run here.
    template<typename T>
    union DetachedObject {
        template<typename... Args>
        explicit DetachedObject(std::in_place_t, Args&&... args)
            : value(std::forward<Args>(args)...) {}

        DetachedObject(const DetachedObject&) = delete;
        DetachedObject& operator=(const DetachedObject&) = delete;

        ~DetachedObject() {}

        T value;
    };

    /// Tells whether an insertion in a full vector copies the value first, instead of finding where it is after the elements move.
    ///
    /// The address of the value is then never needed, so the compiler can keep a small value in registers in the whole insertion.
    template<typename T>
    inline constexpr bool COPIES_BEFORE_GROWING = IS_BITWISE_COPYABLE<T> && sizeof(T) <= 2 * sizeof(void*);

    /// @brief Implements the functions shared by `Vector`, `InlineVector` and `FixedVector`.
    ///
    /// Growing the vector, inserting elements and removing them moves the others by copying their bytes.
    /// Move constructors and destructors do not run for the elements that move.
    ///
    /// If elements are added and there is no room for them, the functions report the failure through `fail()`, which does not return.
    /// Only `try_push_back()` returns `false` instead.
    ///
    /// If a constructor of `T` throws, the vector keeps the elements it had and the exception propagates. The capacity can still increase.
    ///
    /// `Derived` holds the storage and provides:
    /// - `data()`, `size()` and `capacity()`.
    /// - `set_size(count)`, which only stores the number of elements.
    /// - `grow(required)`, which increases the capacity to at least `required` and keeps the elements. On failure, calls `fail()`.
    /// - `try_grow(required)`, which does the same but, on failure, returns `false` and changes nothing.
    /// - `vacate(first, count)`, which receives storage that no longer holds elements, after they are removed or their insertion fails.
    ///   `FixedVector` fills it with zeros.
    ///
    /// `grow()` and `try_grow()` are called only if `required` is greater than `capacity()`.
    template<typename Derived, typename T>
    class VectorBase {
        static_assert(std::is_object_v<T> && !std::is_array_v<T> && !std::is_const_v<T> && !std::is_volatile_v<T>);

    public:
        [[nodiscard]] bool empty() const noexcept { return self().size() == 0; }

        /// @pre `index` is less than `size()`.
        [[nodiscard]] T& operator[](std::uint32_t index) noexcept {
            Derived& vector = static_cast<Derived&>(*this);
            BRASA_PRECONDITION(index < vector.size(), "vector index out of range");
            return vector.data()[index];
        }

        /// @pre `index` is less than `size()`.
        [[nodiscard]] const T& operator[](std::uint32_t index) const noexcept {
            const Derived& vector = static_cast<const Derived&>(*this);
            BRASA_PRECONDITION(index < vector.size(), "vector index out of range");
            return vector.data()[index];
        }

        /// @pre The vector is not empty.
        [[nodiscard]] T& front() noexcept {
            BRASA_PRECONDITION(!empty(), "vector is empty");
            return *self().data();
        }

        /// @pre The vector is not empty.
        [[nodiscard]] const T& front() const noexcept {
            BRASA_PRECONDITION(!empty(), "vector is empty");
            return *self().data();
        }

        /// @pre The vector is not empty.
        [[nodiscard]] T& back() noexcept {
            BRASA_PRECONDITION(!empty(), "vector is empty");
            return self().data()[self().size() - 1];
        }

        /// @pre The vector is not empty.
        [[nodiscard]] const T& back() const noexcept {
            BRASA_PRECONDITION(!empty(), "vector is empty");
            return self().data()[self().size() - 1];
        }

        [[nodiscard]] T* begin() noexcept { return self().data(); }

        [[nodiscard]] const T* begin() const noexcept { return self().data(); }

        [[nodiscard]] T* end() noexcept { return self().data() + self().size(); }

        [[nodiscard]] const T* end() const noexcept { return self().data() + self().size(); }

        [[nodiscard]] Span<T> span() noexcept { return Span<T>(self().data(), self().size()); }

        [[nodiscard]] Span<const T> span() const noexcept { return Span<const T>(self().data(), self().size()); }

        /// @brief Adds a copy of `value` at the end.
        ///
        /// Requires a copy constructor. For an element that has only `copy()`, call `push_back(value.copy())`.
        ///
        /// @param value The value to copy. Can be an element of this vector.
        /// @return The new element.
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        T& push_back(const T& value)
            requires std::is_copy_constructible_v<T>
        {
            Derived& vector = static_cast<Derived&>(*this);
            const std::uint32_t size = vector.size();
            if (size != vector.capacity())
                return construct_last(vector, size, value);

            if constexpr (COPIES_BEFORE_GROWING<T>) {
                const T copy(value);
                vector.grow(std::uint64_t{size} + 1);
                return construct_last(vector, size, copy);
            } else {
                const T* const source = make_room_for(&value);
                return construct_last(vector, size, *source);
            }
        }

        /// @brief Moves `value` to a new element at the end.
        ///
        /// @param value The value to move. Can be an element of this vector, which then stays in its moved-from state.
        /// @return The new element.
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        T& push_back(T&& value) {
            Derived& vector = static_cast<Derived&>(*this);
            const std::uint32_t size = vector.size();
            if (size != vector.capacity())
                return construct_last(vector, size, std::move(value));

            if constexpr (COPIES_BEFORE_GROWING<T>) {
                const T copy(value);
                vector.grow(std::uint64_t{size} + 1);
                return construct_last(vector, size, copy);
            } else {
                // SAFETY: `value` is not const, and `source` is its address or the one it moved to.
                T* const source = const_cast<T*>(make_room_for(&value));
                return construct_last(vector, size, std::move(*source));
            }
        }

        /// @brief Constructs a new element at the end.
        ///
        /// @param args Arguments forwarded to the constructor of `T`. They can refer to elements of this vector.
        /// @return The new element.
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        template<typename... Args>
            requires std::is_constructible_v<T, Args&&...>
        T& emplace_back(Args&&... args) {
            Derived& vector = static_cast<Derived&>(*this);
            const std::uint32_t size = vector.size();
            if (size != vector.capacity())
                return construct_last(vector, size, std::forward<Args>(args)...);

            // The arguments can refer to elements of this vector, so they are used before the elements move.
            DetachedObject<T> object(std::in_place, std::forward<Args>(args)...);
            vector.grow(std::uint64_t{size} + 1);
            return *attach(open_gap(size, 1), object);
        }

        /// @brief Adds a copy of `value` at the end like `push_back()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @param value The value to copy. Can be an element of this vector.
        /// @return `false` if the vector is full and cannot grow. The vector is then unchanged.
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        [[nodiscard]] bool try_push_back(const T& value)
            requires std::is_copy_constructible_v<T>
        {
            const T* const source = try_make_room_for(&value);
            if (source == nullptr)
                return false;

            construct_last(self(), self().size(), *source);
            return true;
        }

        /// @brief Moves `value` to the end like `push_back()`, but returns `false` on failure instead of calling `fail()`.
        ///
        /// @param value The value to move. Can be an element of this vector, which then stays in its moved-from state.
        /// @return `false` if the vector is full and cannot grow. The vector and `value` are then unchanged, so `value` can still be used.
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        [[nodiscard]] bool try_push_back(T&& value) {
            // SAFETY: `value` is not const, and `source` is its address or the one it moved to.
            T* const source = const_cast<T*>(try_make_room_for(&value));
            if (source == nullptr)
                return false;

            construct_last(self(), self().size(), std::move(*source));
            return true;
        }

        /// @brief Inserts a copy of `value` at `index`, keeping the order of the other elements.
        ///
        /// @param index Position of the new element. `size()` adds it at the end.
        /// @param value The value to copy. Can be an element of this vector.
        /// @return The new element.
        /// @pre `index` is at most `size()`.
        /// @note Invalidates: pointers and references to the elements from `index` on, or to all elements if the capacity changes.
        T& insert(std::uint32_t index, const T& value)
            requires std::is_copy_constructible_v<T>
        {
            return emplace(index, value);
        }

        /// @brief Moves `value` to a new element at `index`, keeping the order of the other elements.
        ///
        /// @param index Position of the new element. `size()` adds it at the end.
        /// @param value The value to move. Can be an element of this vector, which then stays in its moved-from state.
        /// @return The new element.
        /// @pre `index` is at most `size()`.
        /// @note Invalidates: pointers and references to the elements from `index` on, or to all elements if the capacity changes.
        T& insert(std::uint32_t index, T&& value) { return emplace(index, std::move(value)); }

        /// @brief Inserts copies of `values` at `index`, keeping the order of the other elements.
        ///
        /// Each value is copied with its copy constructor or, if it has none, with its own `copy()`.
        ///
        /// @param index Position of the first new element. `size()` adds them at the end.
        /// @param values The values to copy. Unlike in `append()`, they cannot be elements of this vector.
        /// @pre `index` is at most `size()`.
        /// @note Invalidates: pointers and references to the elements from `index` on, or to all elements if the capacity changes.
        void insert(std::uint32_t index, Span<const T> values)
            requires CopyableElement<T>
        {
            BRASA_PRECONDITION(index <= self().size(), "vector index out of range");
            BRASA_PRECONDITION(!contains_address(values.data()) || values.empty(), "a vector cannot insert its own elements in the middle");
            const std::uint64_t required = std::uint64_t{self().size()} + values.size();
            if (required > self().capacity())
                self().grow(required);

            insert_copies(index, values);
        }

        /// @brief Adds copies of `values` at the end.
        ///
        /// Each value is copied with its copy constructor or, if it has none, with its own `copy()`.
        ///
        /// @param values The values to copy. Can be elements of this vector, as in `vector.append(vector)`.
        /// @note Invalidates: pointers and references to all elements, if the capacity changes.
        void append(Span<const T> values)
            requires CopyableElement<T>
        {
            const std::uint64_t required = std::uint64_t{self().size()} + values.size();
            if (required > self().capacity()) {
                const bool own_elements = contains_address(values.data());
                const std::size_t offset = own_elements ? static_cast<std::size_t>(values.data() - self().data()) : 0;
                self().grow(required);
                if (own_elements)
                    values = Span<const T>(self().data() + offset, values.size());
            }

            insert_copies(self().size(), values);
        }

        /// @brief Changes the number of elements to `count`.
        ///
        /// Destroys elements from the end, or adds value-initialized ones, which are zero for types such as `int`.
        /// Never reduces the capacity.
        ///
        /// @note Invalidates: pointers and references to the removed elements, or to all elements if the capacity changes.
        void resize(std::uint32_t count)
            requires std::is_default_constructible_v<T>
        {
            resize_with<std::is_nothrow_default_constructible_v<T>>(count, [](void* storage) { ::new (storage) T(); });
        }

        /// @brief Changes the number of elements to `count`, filling new positions with copies of `value`.
        ///
        /// Destroys elements from the end if there are more than `count`. Never reduces the capacity.
        ///
        /// @param count The new number of elements.
        /// @param value The value to copy to each new element. Existing elements do not change. Can be an element of this vector.
        /// @note Invalidates: pointers and references to the removed elements, or to all elements if the capacity changes.
        void resize(std::uint32_t count, const T& value)
            requires std::is_copy_constructible_v<T>
        {
            if (count <= self().capacity()) {
                // `value` can be one of the elements removed here, but removing elements makes no copies.
                resize_with<std::is_nothrow_copy_constructible_v<T>>(count, [&value](void* storage) { ::new (storage) T(value); });
                return;
            }

            // `value` can be an element of this vector, which moves when the vector grows.
            // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
            const T copy(value);
            resize_with<std::is_nothrow_copy_constructible_v<T>>(count, [&copy](void* storage) { ::new (storage) T(copy); });
        }

        /// @brief Destroys all elements but keeps the capacity.
        void clear() noexcept { remove_last(self().size()); }

        /// @brief Destroys the last element.
        ///
        /// @pre The vector is not empty.
        void pop_back() noexcept {
            BRASA_PRECONDITION(!empty(), "vector is empty");
            remove_last(1);
        }

        /// @brief Removes the element at `index`, keeping the order of the others.
        ///
        /// If the order does not matter, `erase_swap()` moves at most one element.
        ///
        /// @pre `index` is less than `size()`.
        /// @note Invalidates: pointers and references to the elements from `index` on.
        /// @note Cost: moves every element after `index`.
        void erase(std::uint32_t index) noexcept { erase(index, 1); }

        /// @brief Removes `count` elements starting at `index`, keeping the order of the others.
        ///
        /// @pre `index + count` is at most `size()`.
        /// @note Invalidates: pointers and references to the elements from `index` on.
        /// @note Cost: moves every element after the removed ones.
        void erase(std::uint32_t index, std::uint32_t count) noexcept {
            const std::uint32_t size = self().size();
            BRASA_PRECONDITION(index <= size && count <= size - index, "vector index out of range");
            T* const first = self().data() + index;
            destroy_elements(first, count);
            // SAFETY: the elements are trivially relocatable, and the ones overwritten here were destroyed.
            move_bytes(first, first + count, std::size_t{size - index - count} * sizeof(T));
            self().set_size(size - count);
            self().vacate(self().data() + (size - count), count);
        }

        /// @brief Removes the element at `index` and moves the last element to its place.
        ///
        /// Moves at most one element, unlike `erase()`, but changes the order.
        ///
        /// @pre `index` is less than `size()`.
        /// @note Invalidates: pointers and references to the removed element and to the last one.
        void erase_swap(std::uint32_t index) noexcept {
            const std::uint32_t size = self().size();
            BRASA_PRECONDITION(index < size, "vector index out of range");
            T* const element = self().data() + index;
            T* const last = self().data() + (size - 1);
            destroy_elements(element, 1);
            // SAFETY: the elements are trivially relocatable, and `element` was destroyed.
            if (element != last)
                copy_bytes(element, last, sizeof(T));

            self().set_size(size - 1);
            self().vacate(last, 1);
        }

        /// @brief Removes the first element equal to `value`, keeping the order of the others.
        ///
        /// @param value The value to look for. Can be an element of this vector.
        /// @return `false` if no element is equal to `value`.
        /// @note Invalidates: pointers and references to the removed element and to the ones after it.
        /// @warning The comparison must not throw. If it does, `std::terminate()` is called.
        bool erase_value(const T& value) noexcept
            requires requires(const T& left, const T& right) { static_cast<bool>(left == right); }
        {
            for (std::uint32_t index = 0; index < self().size(); ++index) {
                if (static_cast<bool>(self().data()[index] == value)) {
                    erase(index);
                    return true;
                }
            }

            return false;
        }

        /// @brief Removes every element for which `predicate` returns `true`, keeping the order of the others.
        ///
        /// @param predicate Called once for each element, in order, with a reference to it.
        /// @return Number of elements removed.
        /// @note Invalidates: pointers and references to the first removed element and to the ones after it.
        /// @warning `predicate` must not throw. If it does, `std::terminate()` is called.
        /// It must not access the vector either, because elements are destroyed and moved between the calls.
        template<typename Predicate>
        std::uint32_t erase_if(Predicate predicate) noexcept {
            T* const elements = self().data();
            const std::uint32_t size = self().size();
            std::uint32_t kept = 0;
            for (std::uint32_t index = 0; index < size; ++index) {
                if (static_cast<bool>(predicate(elements[index]))) {
                    destroy_elements(elements + index, 1);
                    continue;
                }

                // SAFETY: the elements are trivially relocatable, and the one at `kept` was removed or already moved.
                if (kept != index)
                    copy_bytes(elements + kept, elements + index, sizeof(T));

                ++kept;
            }

            self().set_size(kept);
            self().vacate(elements + kept, size - kept);
            return size - kept;
        }

    protected:
        VectorBase() = default;
        VectorBase(const VectorBase&) = default;
        VectorBase& operator=(const VectorBase&) = default;
        ~VectorBase() = default;

    private:
        /// Undoes a partial insertion if the constructor of an element throws.
        ///
        /// Destroys the elements already constructed in the gap and moves the ones after it back to their original position.
        /// The size of the vector must change only after all the new elements are constructed.
        class GapGuard {
        public:
            GapGuard(Derived& vector, std::uint32_t index, std::uint32_t gap_size) noexcept
                : m_vector(vector)
                , m_index(index)
                , m_gap_size(gap_size) {}

            GapGuard(const GapGuard&) = delete;
            GapGuard& operator=(const GapGuard&) = delete;

            ~GapGuard() {
                if (m_constructed == m_gap_size)
                    return;

                T* const gap = m_vector.data() + m_index;
                destroy_elements(gap, m_constructed);
                // SAFETY: the elements are trivially relocatable, and return to where they were before the insertion.
                move_bytes(gap, gap + m_gap_size, std::size_t{m_vector.size() - m_index} * sizeof(T));
                m_vector.vacate(m_vector.data() + m_vector.size(), m_gap_size);
            }

            void add_constructed() noexcept { ++m_constructed; }

        private:
            Derived& m_vector;
            std::uint32_t m_index;
            std::uint32_t m_gap_size;
            std::uint32_t m_constructed = 0;
        };

        [[nodiscard]] Derived& self() noexcept { return static_cast<Derived&>(*this); }

        [[nodiscard]] const Derived& self() const noexcept { return static_cast<const Derived&>(*this); }

        [[nodiscard]] bool contains_address(const T* address) const noexcept {
            // Integers are compared because `address` can point into another object.
            const auto first = reinterpret_cast<std::uintptr_t>(self().data());
            const auto position = reinterpret_cast<std::uintptr_t>(address);
            return position >= first && position < first + std::size_t{self().size()} * sizeof(T);
        }

        // Makes room for one more element in a full vector and returns the address of `value`.
        // The address changes if `value` is an element of this vector and the elements moved.
        [[nodiscard]] const T* make_room_for(const T* value) {
            const bool own_element = contains_address(value);
            const std::size_t offset = own_element ? static_cast<std::size_t>(value - self().data()) : 0;
            self().grow(std::uint64_t{self().size()} + 1);
            return own_element ? self().data() + offset : value;
        }

        // Like `make_room_for()`, but accepts a vector that is not full and returns null if the vector cannot grow.
        [[nodiscard]] const T* try_make_room_for(const T* value) noexcept {
            if (self().size() != self().capacity())
                return value;

            const bool own_element = contains_address(value);
            const std::size_t offset = own_element ? static_cast<std::size_t>(value - self().data()) : 0;
            if (!self().try_grow(std::uint64_t{self().size()} + 1))
                return nullptr;

            return own_element ? self().data() + offset : value;
        }

        // Constructs an element after the last one. `size` is the current size of `vector`, already read by the callers.
        // SAFETY: the callers made room for the element, so the storage after the last one is free.
        template<typename... Args>
        static T& construct_last(Derived& vector, std::uint32_t size, Args&&... args) {
            T* element = vector.data() + size;
            if constexpr (std::is_nothrow_constructible_v<T, Args&&...>) {
                element = ::new (static_cast<void*>(element)) T(std::forward<Args>(args)...);
            } else {
                GapGuard guard(vector, size, 1);
                element = ::new (static_cast<void*>(element)) T(std::forward<Args>(args)...);
                guard.add_constructed();
            }

            vector.set_size(size + 1);
            return *element;
        }

        template<typename... Args>
        T& emplace(std::uint32_t index, Args&&... args) {
            BRASA_PRECONDITION(index <= self().size(), "vector index out of range");
            // The arguments can refer to elements of this vector, so they are used before the elements move.
            DetachedObject<T> object(std::in_place, std::forward<Args>(args)...);
            if (self().size() == self().capacity())
                self().grow(std::uint64_t{self().size()} + 1);

            return *attach(open_gap(index, 1), object);
        }

        // Moves the elements from `index` on to leave space for `count` new ones, without changing the size.
        // The capacity must already be enough.
        [[nodiscard]] T* open_gap(std::uint32_t index, std::uint32_t count) noexcept {
            T* const gap = self().data() + index;
            // SAFETY: the elements are trivially relocatable, and the capacity covers their new positions.
            move_bytes(gap + count, gap, std::size_t{self().size() - index} * sizeof(T));
            return gap;
        }

        // Moves `object` into the gap left by `open_gap()` and counts it as an element.
        T* attach(T* gap, const DetachedObject<T>& object) noexcept {
            // SAFETY: `T` is trivially relocatable, and `DetachedObject` does not destroy its value.
            copy_bytes(gap, &object.value, sizeof(T));
            self().set_size(self().size() + 1);
            return gap;
        }

        // Copies `values` to `index`. The capacity must already be enough.
        void insert_copies(std::uint32_t index, Span<const T> values) {
            const std::uint32_t count = values.size();
            T* const gap = open_gap(index, count);
            if constexpr (IS_BITWISE_COPYABLE<T>) {
                copy_bytes(gap, values.data(), std::size_t{count} * sizeof(T));
            } else {
                GapGuard guard(self(), index, count);
                for (std::uint32_t position = 0; position < count; ++position) {
                    construct_copy(gap + position, values.data()[position]);
                    guard.add_constructed();
                }
            }

            self().set_size(self().size() + count);
        }

        // `construct` receives the storage of each new element and constructs it there. `Nothrow` tells that it never throws.
        template<bool Nothrow, typename Construct>
        void resize_with(std::uint32_t count, Construct construct) {
            if (count <= self().size()) {
                remove_last(self().size() - count);
                return;
            }

            if (count > self().capacity())
                self().grow(count);

            T* const first = self().data() + self().size();
            const std::uint32_t added = count - self().size();
            if constexpr (Nothrow) {
                // Without the guard, compilers can replace this loop with a single `memset`.
                for (std::uint32_t position = 0; position < added; ++position)
                    construct(static_cast<void*>(first + position));
            } else {
                GapGuard guard(self(), self().size(), added);
                for (std::uint32_t position = 0; position < added; ++position) {
                    construct(static_cast<void*>(first + position));
                    guard.add_constructed();
                }
            }

            self().set_size(count);
        }

        void remove_last(std::uint32_t count) noexcept {
            const std::uint32_t kept = self().size() - count;
            T* const first = self().data() + kept;
            destroy_elements(first, count);
            self().set_size(kept);
            self().vacate(first, count);
        }
    };
}
