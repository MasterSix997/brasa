#include <gtest/gtest.h>

#include <brasa_core/type/relocatable.hpp>

namespace {
    struct Plain {
        int value;
    };

    struct Undeclared {
        Undeclared(Undeclared&&) noexcept {}
        ~Undeclared() {}
    };

    struct Declared {
        Declared(Declared&&) noexcept {}
        ~Declared() {}
    };

    // Make the template nontrivial so the default cannot mask whether the opt-in applies to just one specialization.
    template<typename A, typename B>
    struct DeclaredPair {
        ~DeclaredPair() {}
    };
}

BRASA_TRIVIALLY_RELOCATABLE(Declared);
BRASA_TRIVIALLY_RELOCATABLE(DeclaredPair<int, float>);

TEST(Relocatable, TriviallyCopyable_IsRelocatableByDefault) {
    EXPECT_TRUE(brasa::is_trivially_relocatable_v<int>);
    EXPECT_TRUE(brasa::is_trivially_relocatable_v<Plain*>);
    EXPECT_TRUE(brasa::is_trivially_relocatable_v<Plain>);
}

TEST(Relocatable, NonTrivial_NeedsDeclaration) {
    EXPECT_FALSE(brasa::is_trivially_relocatable_v<Undeclared>);
    EXPECT_TRUE(brasa::is_trivially_relocatable_v<Declared>);
}

TEST(Relocatable, Declaration_AcceptsTemplateArguments) {
    EXPECT_TRUE((brasa::is_trivially_relocatable_v<DeclaredPair<int, float>>));
    EXPECT_FALSE((brasa::is_trivially_relocatable_v<DeclaredPair<float, int>>));
}

TEST(Relocatable, QualifiersAndExtents_FollowTheElement) {
    EXPECT_TRUE(brasa::is_trivially_relocatable_v<const Declared>);
    EXPECT_TRUE(brasa::is_trivially_relocatable_v<volatile Declared>);
    EXPECT_TRUE(brasa::is_trivially_relocatable_v<const Declared[2][3]>);
    EXPECT_FALSE(brasa::is_trivially_relocatable_v<const Undeclared[2]>);
}
