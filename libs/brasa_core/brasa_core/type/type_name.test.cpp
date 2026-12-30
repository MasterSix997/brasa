#include <brasa_core/string_view.hpp>
#include <brasa_core/type/type_name.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>

using namespace brasa;

namespace naming {
    struct Position {};

    class Renderer {};

    // `structure` and `classy` start with the same letters as the keywords that MSVC writes before type names, and must keep them.
    struct structure {};

    enum class classy : std::uint8_t {
        One
    };

    template<typename... Types>
    struct Group {
        struct Member {};
    };
}

namespace {
    static_assert(type_name<int>() == "int");
    static_assert(type_name<naming::Position>() == "naming::Position");
    static_assert(type_name<naming::Renderer>() == "naming::Renderer");
    static_assert(type_name<naming::structure>() == "naming::structure");
    static_assert(type_name<naming::classy>() == "naming::classy");
    static_assert(type_name<const naming::Position&>() == "naming::Position");
    static_assert(type_name<naming::Group<naming::Position>>() == "naming::Group<naming::Position>");
    static_assert(type_name<naming::Group<naming::Position>::Member>() == "naming::Group<naming::Position>::Member");

    static_assert(short_type_name<int>() == "int");
    static_assert(short_type_name<unsigned int>() == "unsigned int");
    static_assert(short_type_name<const naming::Position&>() == "Position");
    static_assert(short_type_name<naming::Group<int, naming::Group<naming::classy>>>() == "Group");
    static_assert(short_type_name<naming::Group<int, naming::Renderer>::Member>() == "Member");
}

TEST(TypeName, Text_IsNullTerminated) {
    EXPECT_EQ(std::strlen(type_name<naming::Position>().data()), type_name<naming::Position>().size());
}
