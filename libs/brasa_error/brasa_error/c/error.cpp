#include "error.h"

#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/c/bridge.hpp>

#if defined(BRASA_ERROR_FAULT)
#include <brasa_error/fault/assert.hpp>
#endif

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <type_traits>

using brasa::err::detail::ErrorRecord;

static_assert(sizeof(brasa_error) == sizeof(ErrorRecord));
static_assert(alignof(brasa_error) == alignof(ErrorRecord));
static_assert(offsetof(ErrorRecord, data) == 0);
static_assert(std::is_standard_layout_v<ErrorRecord>);
static_assert(std::is_trivially_copyable_v<brasa_error>);
static_assert(std::is_trivially_destructible_v<brasa_error>);
static_assert(std::is_nothrow_move_constructible_v<ErrorRecord>);

#if defined(BRASA_ERROR_FAULT)
static_assert(brasa::err::c::exported_domain_id<brasa::err::FaultKind>() == BRASA_ERROR_FAULT_KIND_DOMAIN);
static_assert(brasa::err::c::exported_domain_id<brasa::err::FaultCode>() == BRASA_ERROR_FAULT_CODE_DOMAIN);
static_assert(brasa::err::c::exported_domain_id<brasa::err::AssertCode>() == BRASA_ERROR_ASSERT_CODE_DOMAIN);
static_assert(static_cast<unsigned>(brasa::err::FaultKind::Precondition) == BRASA_ERROR_FAULT_PRECONDITION);
static_assert(static_cast<unsigned>(brasa::err::FaultKind::Postcondition) == BRASA_ERROR_FAULT_POSTCONDITION);
static_assert(static_cast<unsigned>(brasa::err::FaultKind::Invariant) == BRASA_ERROR_FAULT_INVARIANT);
static_assert(static_cast<unsigned>(brasa::err::FaultKind::Unreachable) == BRASA_ERROR_FAULT_UNREACHABLE);
static_assert(static_cast<unsigned>(brasa::err::FaultKind::DebugCheck) == BRASA_ERROR_FAULT_DEBUG_CHECK);
static_assert(static_cast<unsigned>(brasa::err::FaultKind::Integrity) == BRASA_ERROR_FAULT_INTEGRITY);
static_assert(static_cast<unsigned>(brasa::err::FaultKind::UnhandledError) == BRASA_ERROR_FAULT_UNHANDLED_ERROR);
static_assert(static_cast<unsigned>(brasa::err::FaultKind::Raised) == BRASA_ERROR_FAULT_RAISED);
static_assert(static_cast<unsigned>(brasa::err::FaultKind::Panic) == BRASA_ERROR_FAULT_PANIC);
static_assert(static_cast<unsigned>(brasa::err::FaultCode::Panic) == BRASA_ERROR_FAULT_CODE_PANIC);
static_assert(static_cast<unsigned>(brasa::err::AssertCode::Failed) == BRASA_ERROR_ASSERT_FAILED);
static_assert(static_cast<unsigned>(brasa::err::AssertCode::Unreachable) == BRASA_ERROR_ASSERT_UNREACHABLE);
#endif

namespace {
    brasa_string_view_t to_c(brasa::StringView text) noexcept {
        return std::bit_cast<brasa_string_view_t>(text);
    }
}

extern "C" {

bool brasa_error_failed(const brasa_error* error) noexcept {
    return error->data.domain != nullptr;
}

uint64_t brasa_error_domain(const brasa_error* error) noexcept {
    return brasa_error_failed(error) ? brasa::err::detail::record_domain(*error)->id : 0;
}

brasa_string_view_t brasa_error_domain_name(const brasa_error* error) noexcept {
    return brasa_error_failed(error) ? to_c(brasa::err::detail::record_domain(*error)->name) : brasa_string_view_t{};
}

uint32_t brasa_error_code(const brasa_error* error) noexcept {
    return brasa_error_failed(error) ? error->data.code : 0;
}

brasa_string_view_t brasa_error_code_name(const brasa_error* error) noexcept {
    return brasa_error_failed(error) ? to_c(brasa::err::detail::record_domain(*error)->code_name(error->data.code)) : brasa_string_view_t{};
}

brasa_string_view_t brasa_error_message(const brasa_error* error) noexcept {
    return brasa_error_failed(error) ? to_c(brasa::err::detail::message(*error)) : brasa_string_view_t{};
}

brasa_error_origin brasa_error_origin_of(const brasa_error* error) noexcept {
    if (!brasa_error_failed(error))
        return {};

    const auto& value = error->data;
    return {value.file, value.function, value.line};
}

size_t brasa_error_field_count(const brasa_error* error) noexcept {
    return brasa_error_failed(error) ? brasa::err::detail::fields(*error).size() : 0;
}

brasa_error_field brasa_error_field_at(const brasa_error* error, size_t index) noexcept {
    if (!brasa_error_failed(error))
        return {};

    const auto fields = brasa::err::detail::fields(*error);
#if defined(BRASA_ERROR_FAULT)
    ERR_ASSERT_PRECONDITION(index < fields.size());
#else
    if (index >= fields.size())
        std::abort();
#endif

    const auto& field = fields[static_cast<std::uint32_t>(index)];
    return {to_c(field.key), to_c(field.value)};
}

const uintptr_t* brasa_error_frames(const brasa_error* error, size_t* count) noexcept {
    const auto frames = brasa_error_failed(error) ? brasa::err::detail::raw_frames(*error) : brasa::Span<const std::uintptr_t>{};
    *count = frames.size();
    return frames.empty() ? nullptr : frames.data();
}

const brasa_error* brasa_error_cause(const brasa_error* error) noexcept {
    if (!brasa_error_failed(error))
        return nullptr;

    return static_cast<const brasa_error*>(brasa::err::detail::cause(*error));
}

size_t brasa_error_describe(const brasa_error* error, char* buffer, size_t size) noexcept {
    const brasa::String text = brasa_error_failed(error) ? brasa::err::describe(brasa::err::c::view(*error)) : brasa::String{};
    if (size != 0) {
        const size_t count = std::min<size_t>(text.size(), size - 1);
        // SAFETY: count fits both text and the buffer capacity promised by the caller.
        std::memcpy(buffer, text.c_str(), count);
        buffer[count] = '\0';
    }
    return text.size();
}

brasa_error brasa_error_take(brasa_error* error) noexcept {
    brasa_error out = *error;
    *error = {};
    return out;
}

void brasa_error_reset(brasa_error* error) noexcept {
    brasa::err::detail::reset_record(*error);
}
}
