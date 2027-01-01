#include <brasa_core/fixed_string.hpp>
#include <brasa_core/hash/default_hash.hpp>
#include <brasa_core/name.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>

#include <gtest/gtest.h>

#include <cstdint>

using namespace brasa;

namespace {
    enum class Color : std::uint8_t {
        Red = 3
    };

    static_assert(DefaultHash<int>{}(7) == 7 && DefaultHash<Color>{}(Color::Red) == 3);
    static_assert(DefaultHash<Name>{}(Name("a")) == Name("a").hash());
    static_assert(hash_combine(1, 2) != hash_combine(2, 1) && hash_combine(0, 1) != hash_combine(0, 2));
}

TEST(DefaultHash, EqualTexts_HaveTheSameHashInEveryType) {
    const std::uint64_t expected = DefaultHash<StringView>{}("text");
    EXPECT_EQ(DefaultHash<String>{}(String("text")), expected);
    EXPECT_EQ(DefaultHash<FixedString32>{}(FixedString32("text")), expected);
}
