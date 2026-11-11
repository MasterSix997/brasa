#include <brasa_error/fault.hpp>

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {
    enum class CheckCode : std::uint8_t { failed };

    // Reaching abort is the expected end. Exiting cleanly here keeps CTest from counting the abort as a crash.
    extern "C" void on_abort(int) {
        std::_Exit(0);
    }
}

int main() {
#if defined(_WIN32)
    // The debug runtime shows its abort dialog before the signal handler runs, and the dialog would hang the test.
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    std::signal(SIGABRT, on_abort);
    if (brasa::err::fault_containment_available()) {
        std::puts("containment reported as available");
        return 1;
    }

    [[maybe_unused]] const auto outcome = brasa::err::execution_unit({.name = "Check"}, [] {
        brasa::err::raise(CheckCode::failed);
    });
    std::puts("unit returned after a raise");
    return 1;
}
