#include "error.hpp"

#include <brasa_core/memory/allocator.hpp>
#include <brasa_core/memory/create.hpp>
#include <brasa_core/span.hpp>
#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_core/unique.hpp>
#include <brasa_core/vector.hpp>
#include <brasa_error/detail/domain_info.hpp>
#include <brasa_error/detail/record.hpp>

#include <cstddef>
#include <cstdint>
#include <new>
#include <source_location>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <execinfo.h>
#endif

// Defined here and not in a header, so that the behavior does not depend on the flags of the code that uses the library.
#ifndef BRASA_ERR_CAPTURE_ORIGIN_TRACE
#ifdef NDEBUG
#define BRASA_ERR_CAPTURE_ORIGIN_TRACE 0
#else
#define BRASA_ERR_CAPTURE_ORIGIN_TRACE 1
#endif
#endif

namespace brasa::err::detail {
    struct ErrorDetails {
        String message;
        Vector<ErrorField> fields;
        Unique<ErrorRecord> cause;
        Vector<std::uintptr_t> frames;
    };

    namespace {
        ErrorDetails* record_details(const brasa_error& record) noexcept {
            // SAFETY: `details` is null or points to an `ErrorDetails` created by this file.
            return static_cast<ErrorDetails*>(record.data.details);
        }
    }

    std::size_t capture_frames(Span<std::uintptr_t> out, std::size_t skip) noexcept {
        constexpr std::size_t MAX_FRAMES = 64;
        void* frames[MAX_FRAMES]{};
        [[maybe_unused]] const std::size_t dropped = skip + 1;
        std::size_t count = 0;
        std::size_t first = 0;
#if defined(_WIN32)
        // Windows drops the leading frames itself during the capture.
        count = CaptureStackBackTrace(static_cast<ULONG>(dropped), static_cast<ULONG>(MAX_FRAMES), frames, nullptr);
#elif defined(__unix__) || defined(__APPLE__)
        // backtrace() has no skip argument, so the leading frames are dropped while copying.
        count = static_cast<std::size_t>(backtrace(frames, static_cast<int>(MAX_FRAMES)));
        first = dropped;
#endif
        std::uint32_t written = 0;
        for (std::size_t i = first; i < count && written < out.size(); ++i) {
            // SAFETY: `i` is less than `count`, which is at most `MAX_FRAMES`.
            out[written++] = reinterpret_cast<std::uintptr_t>(frames[i]);
        }
        return written;
    }

    namespace {
        void capture_origin_frames([[maybe_unused]] ErrorRecord& record) noexcept {
#if BRASA_ERR_CAPTURE_ORIGIN_TRACE
            constexpr std::size_t MAX_ORIGIN_FRAMES = 32;
            std::uintptr_t frames[MAX_ORIGIN_FRAMES]{};
            // Skips the frames of this function and of the `ErrorRecord` constructor.
            const auto count = static_cast<std::uint32_t>(capture_frames(frames, 2));
            if (count == 0) {
                return;
            }
            // An error must be created even without memory, so a failed allocation only loses the stack.
            Vector<std::uintptr_t> stored;
            if (!stored.try_reserve(count)) {
                return;
            }
            void* const block = memory::default_allocator().try_allocate(sizeof(ErrorDetails), alignof(ErrorDetails));
            if (block == nullptr) {
                return;
            }
            stored.append(Span<const std::uintptr_t>(frames, count));
            // SAFETY: `block` is uninitialized and has the size and alignment of `ErrorDetails`.
            // `reset_record()` frees it with the same allocator.
            auto* const details = ::new (block) ErrorDetails;
            details->frames = std::move(stored);
            record.data.details = details;
#endif
        }

        ErrorDetails& ensure_details(ErrorRecord& record) {
            if (!record.data.details) {
                record.data.details = memory::create<ErrorDetails>(nullptr);
            }
            return *record_details(record);
        }
    }

    void reset_record(brasa_error& record) noexcept {
        memory::destroy(nullptr, record_details(record));
        record = {};
    }

    ErrorRecord::ErrorRecord() noexcept
        : brasa_error{} {}

    ErrorRecord::ErrorRecord(const DomainInfo& info, std::uint32_t value, std::source_location site) noexcept
        : brasa_error{{{&info, value, Origin::from(site).line, Origin::from(site).file, Origin::from(site).function, nullptr}}} {
        if (info.capture_origin_trace) {
            capture_origin_frames(*this);
        }
    }

    ErrorRecord::~ErrorRecord() {
        reset_record(*this);
    }

    ErrorRecord::ErrorRecord(ErrorRecord&& other) noexcept
        : brasa_error(static_cast<const brasa_error&>(other)) {
        other.data.details = nullptr;
    }

    ErrorRecord& ErrorRecord::operator=(ErrorRecord&& other) noexcept {
        if (this != &other) {
            reset_record(*this);
            static_cast<brasa_error&>(*this) = static_cast<const brasa_error&>(other);
            other.data.details = nullptr;
        }
        return *this;
    }

    void set_message(ErrorRecord& record, String text) {
        ensure_details(record).message = std::move(text);
    }

    void add_field(ErrorRecord& record, String key, String value) {
        ensure_details(record).fields.push_back(ErrorField{std::move(key), std::move(value)});
    }

    void set_cause(ErrorRecord& record, ErrorRecord&& cause) {
        ensure_details(record).cause = make_unique<ErrorRecord>(std::move(cause));
    }

    StringView message(const brasa_error& record) noexcept {
        return record.data.details ? record_details(record)->message.view() : StringView{};
    }

    Span<const ErrorField> fields(const brasa_error& record) noexcept {
        return record.data.details ? Span<const ErrorField>(record_details(record)->fields)
                                   : Span<const ErrorField>{};
    }

    Span<const std::uintptr_t> raw_frames(const brasa_error& record) noexcept {
        return record.data.details ? Span<const std::uintptr_t>(record_details(record)->frames)
                                   : Span<const std::uintptr_t>{};
    }

    const ErrorRecord* cause(const brasa_error& record) noexcept {
        return record.data.details ? record_details(record)->cause.get() : nullptr;
    }
}

namespace brasa::err {
    bool captures_origin_trace() noexcept {
        return BRASA_ERR_CAPTURE_ORIGIN_TRACE != 0;
    }
}
