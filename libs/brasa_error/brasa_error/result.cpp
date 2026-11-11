#include "result.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace brasa::err::detail {
    void add_expect_note(ErrorRecord& error, std::string_view note) {
        add_field(error, "expect", std::string(note));
    }

    void bad_result_access() noexcept {
        std::fputs("brasa::err: wrong Result arm accessed\n", stderr);
        std::abort();
    }
}
