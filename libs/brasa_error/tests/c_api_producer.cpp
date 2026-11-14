#include "c_api_producer.h"

#include <brasa_error/c/bridge.hpp>
#if defined(BRASA_ERROR_FAULT)
#include <brasa_error/fault/context.hpp>
#include <brasa_error/fault/raise.hpp>
#endif

#include <string>
#include <string_view>
#include <utility>

namespace {
    enum class ProducerCode : unsigned { Failed = 7 };
}

template<>
struct brasa::err::domain_traits<ProducerCode> {
    static constexpr std::string_view stable_key = "brasa.test.c_producer";
    static constexpr std::string_view name = "Producer";
};

static_assert(brasa::err::c::exported_domain_id<ProducerCode>() == BRASA_ERROR_TEST_DOMAIN);

extern "C" brasa_error brasa_error_test_produce(void) noexcept {
    auto error = brasa::err::fail(ProducerCode::Failed).set_message(std::string(256, 'p'));
    error.add_field("module", "producer");
#if defined(BRASA_ERROR_FAULT)
    error.add_field("context", brasa::err::context_path());
#endif
    error.set_cause(brasa::err::fail(ProducerCode::Failed).set_message(std::string(256, 'c')));
    return brasa::err::c::release(std::move(error));
}

#if defined(BRASA_ERROR_FAULT)
void brasa_error_test_raise(int* destroyed, bool* after_raise) {
    struct CountDestruction {
        int* count;
        ~CountDestruction() { ++*count; }
    };

    brasa::err::ContextScope context("Producer");
    CountDestruction guard{destroyed};
    volatile bool raise_now = true;
    if (raise_now)
        brasa::err::raise(ProducerCode::Failed, "producer fault");

    *after_raise = true;
}
#endif
