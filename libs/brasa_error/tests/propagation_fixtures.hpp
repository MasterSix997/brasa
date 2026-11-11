#pragma once

#include <brasa_error/brasa_error.hpp>

namespace brasa::err::testing {
    enum class LowCode : unsigned { broken = 1 };
    enum class HighCode : unsigned { wrapped = 2 };

    using Both = Group<LowCode, HighCode>;

    inline Result<int, LowCode> load(bool succeed) {
        if (succeed) {
            return 7;
        }
        return fail(LowCode::broken, "load failed");
    }

    inline Status<LowCode> touch(bool succeed) {
        if (succeed) {
            return ok();
        }
        return fail(LowCode::broken);
    }
}
