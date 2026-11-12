#include <brasa_error/result.hpp>

#include <cstdio>
#include <cstdlib>
#include <source_location>
#include <string>

namespace brasa::err {
    bool has_faults() noexcept {
        return false;
    }
}

namespace brasa::err::detail {
    void raise_failed_unwrap(ErrorRecord&& error, std::source_location site) {
        const std::string text = describe(ErrorView(error));
        const auto line = static_cast<unsigned>(site.line());
        std::fprintf(stderr, "brasa::err: unwrapped error at %s:%u\n%s\n", site.file_name(), line, text.c_str());
        std::abort();
    }
}
