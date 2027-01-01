#include "result.hpp"

#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>

#include <cstdio>
#include <cstdlib>

namespace brasa::err::detail {
    void add_expect_note(ErrorRecord& error, StringView note) {
        add_field(error, String("expect"), String(note));
    }

    void bad_result_access() noexcept {
        std::fputs("brasa::err: wrong Result arm accessed\n", stderr);
        std::abort();
    }
}
