#include <brasa_core/string_view.hpp>
#include <brasa_core/type/enum_name.hpp>

#include <gtest/gtest.h>

#include <cstdint>

using namespace brasa;

namespace labels {
    template<typename... Types>
    struct Group {
        enum class Kind : std::uint8_t {
            First,
            Third = 2
        };
    };

    enum class Color : std::uint8_t {
        Red,
        Green = 3,
        Digit2 = 4,
        Last = 128,
        Beyond = 200
    };

    enum class Offset : std::int8_t {
        Lowest = -128,
        Before = -1,
        Zero = 0,
        Highest = 127
    };

    enum class Wide : std::int64_t {
        TooLow = -129,
        Low = -128,
        High = 128,
        TooHigh = std::int64_t{1} << 40
    };

    enum class Alias : unsigned {
        First = 1,
        Same = 1,
        Other
    };

    enum class Switch : bool {
        Off,
        On
    };

    enum class Empty : unsigned {
    };

    enum Unscoped : unsigned {
        UnscopedValue
    };

    enum WithoutFixedType {
        SomeValue
    };
}

namespace {
    enum class Hidden : unsigned {
        Visible
    };

    static_assert(enum_name(labels::Color::Green) == "Green");
    static_assert(FixedEnum<labels::Unscoped> && !FixedEnum<labels::WithoutFixedType> && !FixedEnum<int>);
}

TEST(EnumName, Enumerator_HasItsName) {
    EXPECT_TRUE(enum_name(labels::Color::Red) == "Red");
    EXPECT_TRUE(enum_name(labels::Color::Digit2) == "Digit2");
    EXPECT_TRUE(enum_name(labels::Color::Last) == "Last");
    EXPECT_TRUE(enum_name(labels::Offset::Lowest) == "Lowest");
    EXPECT_TRUE(enum_name(labels::Offset::Before) == "Before");
    EXPECT_TRUE(enum_name(labels::Offset::Zero) == "Zero");
    EXPECT_TRUE(enum_name(labels::Offset::Highest) == "Highest");
    EXPECT_TRUE(enum_name(labels::Switch::Off) == "Off");
    EXPECT_TRUE(enum_name(labels::Switch::On) == "On");
    EXPECT_TRUE(enum_name(labels::UnscopedValue) == "UnscopedValue");
    EXPECT_TRUE(enum_name(Hidden::Visible) == "Visible");
}

TEST(EnumName, Text_IsNullTerminated) {
    EXPECT_STREQ(enum_name(labels::Color::Red).data(), "Red");
    EXPECT_STREQ(enum_name(labels::Color::Green).data(), "Green");
}

TEST(EnumName, EnumInsideTemplate_HasNames) {
    // The commas in the template arguments must not be read as separators between the values of the enum.
    using Kind = labels::Group<int, labels::Group<int, int>, void (*)(int, int)>::Kind;

    EXPECT_TRUE(enum_name(Kind::First) == "First");
    EXPECT_TRUE(enum_name(static_cast<Kind>(1)).empty());
    EXPECT_TRUE(enum_name(Kind::Third) == "Third");
}

TEST(EnumName, ValueWithoutEnumerator_IsEmpty) {
    EXPECT_TRUE(enum_name(static_cast<labels::Color>(1)).empty());
    EXPECT_TRUE(enum_name(static_cast<labels::Color>(129)).empty());
    EXPECT_TRUE(enum_name(static_cast<labels::Offset>(5)).empty());
    EXPECT_TRUE(enum_name(static_cast<labels::Empty>(0)).empty());
}

TEST(EnumName, ValueOutsideTheRange_IsEmpty) {
    EXPECT_TRUE(enum_name(labels::Color::Beyond).empty());
    EXPECT_TRUE(enum_name(labels::Wide::TooLow).empty());
    EXPECT_TRUE(enum_name(labels::Wide::Low) == "Low");
    EXPECT_TRUE(enum_name(labels::Wide::High) == "High");
    EXPECT_TRUE(enum_name(labels::Wide::TooHigh).empty());
}

TEST(EnumName, RepeatedValue_UsesTheFirstEnumerator) {
    EXPECT_TRUE(enum_name(labels::Alias::Same) == "First");
    EXPECT_TRUE(enum_name(labels::Alias::Other) == "Other");
}
