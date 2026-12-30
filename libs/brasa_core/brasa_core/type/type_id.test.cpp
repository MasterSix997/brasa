#include <brasa_core/type/type_id.hpp>
#include <brasa_core/type/type_name.hpp>

#include <gtest/gtest.h>

#include <unordered_map>

using namespace brasa;

namespace identity {
    struct First {};

    struct Second {};

    static_assert(type_id_of<First>() == type_id_of<const First&>());
    static_assert(type_id_of<First>() != type_id_of<Second>());
    static_assert(type_id_of<First>() == TypeId::from_name("identity::First"));
    static_assert(TypeId().is_null() && !type_id_of<First>().is_null());
}

TEST(TypeId, UnorderedMap_AcceptsItAsKey) {
    std::unordered_map<TypeId, int, TypeIdHash> values;
    values[type_id_of<identity::First>()] = 1;
    values[type_id_of<identity::Second>()] = 2;

    EXPECT_EQ(values.at(TypeId::from_name(type_name<identity::Second>())), 2);
}
