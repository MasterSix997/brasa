#pragma once

#include <type_traits>

namespace brasa {
    /// @brief Tells whether an object of type `T` can be moved to another address by copying its bytes.
    ///
    /// After the copy, the object lives at the destination and the source is raw memory.
    /// The move constructor does not run, and neither does the destructor of the source.
    ///
    /// True by default for trivially copyable types. Declare other types with `BRASA_TRIVIALLY_RELOCATABLE()`.
    /// To declare every specialization of a class template, write a partial specialization of this trait.
    /// Read the value through `is_trivially_relocatable_v`, which also accepts arrays and `const` types.
    ///
    /// @warning Do not declare a type that stores a pointer into itself. After the copy, the pointer still refers to the source address.
    template<typename T>
    struct is_trivially_relocatable : std::is_trivially_copyable<T> {};

    /// @brief Reads `is_trivially_relocatable` for `T`, or for the element type of an array, ignoring `const` and `volatile`.
    template<typename T>
    inline constexpr bool is_trivially_relocatable_v = is_trivially_relocatable<std::remove_cv_t<std::remove_all_extents_t<T>>>::value;
}

/// @brief Declares that a type can be moved to another address by copying its bytes.
///
/// Use it in the global namespace, right after the type definition, so that all code that uses the type sees the declaration.
/// For a template specialization, only that specialization is declared, not the whole template.
///
/// @param ... Qualified name of the type, without `const` or `volatile`.
/// It can contain commas, as in `BRASA_TRIVIALLY_RELOCATABLE(DeclaredPair<int, float>);`.
/// @pre The type does not store pointers into itself, and nothing else depends on its address.
#define BRASA_TRIVIALLY_RELOCATABLE(...)                                                                                                   \
    template<>                                                                                                                             \
    struct brasa::is_trivially_relocatable<__VA_ARGS__> : ::std::true_type {}
