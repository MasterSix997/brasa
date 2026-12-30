#include <brasa_core/hash/fnv.hpp>
#include <brasa_core/string_view.hpp>

#include <gtest/gtest.h>

using namespace brasa;

// Published test vectors of FNV-1a.
static_assert(fnv1a64("") == 0xcbf29ce484222325u);
static_assert(fnv1a64("a") == 0xaf63dc4c8601ec8cu);
static_assert(fnv1a64("foobar") == 0x85944171f73967e8u);

TEST(Fnv1a64, Bytes_HashLikeTheSameText) {
    const char text[] = {'\xC3', '\xA7', '\0', 'x'};

    EXPECT_EQ(fnv1a64(text, 4), fnv1a64(StringView(text, 4)));
    EXPECT_NE(fnv1a64(text, 4), fnv1a64(text, 3));
    EXPECT_EQ(fnv1a64(nullptr, 0), fnv1a64(""));
}
