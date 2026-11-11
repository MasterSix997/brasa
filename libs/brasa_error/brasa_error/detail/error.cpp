#include "error.hpp"

#include <brasa_error/detail/domain_info.hpp>
#include <brasa_error/detail/record.hpp>

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <execinfo.h>
#endif

// Decided here and not in the headers, so consumers built with other flags still share one capture behavior.
#ifndef BRASA_ERR_CAPTURE_ORIGIN_TRACE
#ifdef NDEBUG
#define BRASA_ERR_CAPTURE_ORIGIN_TRACE 0
#else
#define BRASA_ERR_CAPTURE_ORIGIN_TRACE 1
#endif
#endif

namespace brasa::err::detail {
    struct ErrorDetails {
        std::string message;
        std::vector<ErrorField> fields;
        std::unique_ptr<ErrorRecord> cause;
        std::vector<std::uintptr_t> frames;
    };

    namespace {
        ErrorDetails* record_details(const brasa_error& record) noexcept {
            // SAFETY: non-null details points to the ErrorDetails allocated by this module for its owner.
            return static_cast<ErrorDetails*>(record.data.details);
        }
    }

    std::size_t capture_frames(std::span<std::uintptr_t> out, std::size_t skip) noexcept {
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
        std::size_t written = 0;
        for (std::size_t i = first; i < count && written < out.size(); ++i) {
            // SAFETY: capture returns at most MAX_FRAMES addresses and the loop checks the output span bounds.
            out[written++] = reinterpret_cast<std::uintptr_t>(frames[i]);
        }
        return written;
    }

    namespace {
        void capture_origin_frames([[maybe_unused]] ErrorRecord& record) noexcept {
#if BRASA_ERR_CAPTURE_ORIGIN_TRACE
            constexpr std::size_t MAX_ORIGIN_FRAMES = 32;
            std::uintptr_t frames[MAX_ORIGIN_FRAMES]{};
            // Skips this function and the ErrorRecord constructor.
            const std::size_t count = capture_frames(frames, 2);
            if (count == 0) {
                return;
            }
            // Creating an error must not throw, so a failed allocation only loses the frames.
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
            try {
#endif
                auto details = std::make_unique<ErrorDetails>();
                details->frames.assign(frames, frames + count);
                record.data.details = details.release();
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
            } catch (...) {
            }
#endif
#endif
        }

        ErrorDetails& ensure_details(ErrorRecord& record) {
            if (!record.data.details) {
                record.data.details = new ErrorDetails;
            }
            return *record_details(record);
        }
    }

    void reset_record(brasa_error& record) noexcept {
        delete record_details(record);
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

    void set_message(ErrorRecord& record, std::string text) {
        ensure_details(record).message = std::move(text);
    }

    void add_field(ErrorRecord& record, std::string key, std::string value) {
        ensure_details(record).fields.push_back({std::move(key), std::move(value)});
    }

    void set_cause(ErrorRecord& record, ErrorRecord&& cause) {
        ensure_details(record).cause = std::make_unique<ErrorRecord>(std::move(cause));
    }

    std::string_view message(const brasa_error& record) noexcept {
        return record.data.details ? std::string_view(record_details(record)->message) : std::string_view{};
    }

    std::span<const ErrorField> fields(const brasa_error& record) noexcept {
        return record.data.details ? std::span<const ErrorField>(record_details(record)->fields)
                                   : std::span<const ErrorField>{};
    }

    std::span<const std::uintptr_t> raw_frames(const brasa_error& record) noexcept {
        return record.data.details ? std::span<const std::uintptr_t>(record_details(record)->frames)
                                   : std::span<const std::uintptr_t>{};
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
