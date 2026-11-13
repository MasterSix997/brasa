#include <benchmark/benchmark.h>

#include <brasa_error/brasa_error.hpp>

#if defined(BRASA_ERROR_FAULT)
#include <brasa_error/fault.hpp>
#endif

#include <cstdint>
#include <memory>

namespace err = brasa::err;

#if defined(_MSC_VER) && !defined(__clang__)
#define BENCH_NOINLINE __declspec(noinline)
#else
#define BENCH_NOINLINE [[gnu::noinline]]
#endif

namespace {
    enum class Code : std::uint8_t { failed };

    int g_sink = 0;
}

// Failures here are part of the measured flow, like a lookup that misses, so they skip origin stack capture.
template<>
struct err::domain_traits<Code> {
    static constexpr bool capture_origin_trace = false;
};

namespace {
    template<int Levels>
    BENCH_NOINLINE int plain(int value) {
        if constexpr (Levels == 0) {
            return value < 0 ? -1 : value;
        } else {
            const int inner = plain<Levels - 1>(value);
            return inner < 0 ? inner : inner + 1;
        }
    }

    template<int Levels>
    BENCH_NOINLINE err::Result<int, Code> propagated(int value) {
        if constexpr (Levels == 0) {
            if (value < 0)
                return err::fail(Code::failed);

            return value;
        } else {
            ERR_TRY(const int inner, propagated<Levels - 1>(value));
            return inner + 1;
        }
    }

    template<int Levels>
    void plain_int(benchmark::State& state) {
        int value = static_cast<int>(state.range(0));
        for (auto _ : state) {
            benchmark::DoNotOptimize(value);
            benchmark::DoNotOptimize(plain<Levels>(value));
        }
    }

    template<int Levels>
    void result_propagation(benchmark::State& state) {
        int value = static_cast<int>(state.range(0));
        for (auto _ : state) {
            benchmark::DoNotOptimize(value);
            auto result = propagated<Levels>(value);
            benchmark::DoNotOptimize(result);
        }
    }
}

// Argument 1 succeeds, -1 fails at the deepest level and propagates up.
BENCHMARK(plain_int<1>)->Arg(1)->Arg(-1);
BENCHMARK(plain_int<4>)->Arg(1)->Arg(-1);
BENCHMARK(plain_int<16>)->Arg(1)->Arg(-1);
BENCHMARK(result_propagation<1>)->Arg(1)->Arg(-1);
BENCHMARK(result_propagation<4>)->Arg(1)->Arg(-1);
BENCHMARK(result_propagation<16>)->Arg(1)->Arg(-1);

#if defined(BRASA_ERROR_FAULT)
namespace {
    class Silent final : public err::FaultPolicy {
    public:
        [[nodiscard]] err::Resolution resolve(const err::PolicyQuery&) const noexcept override { return {.report = false}; }
    };

    class NullSink final : public err::ReportSink {
    public:
        void write(const err::ReportEvent&) noexcept override { ++g_sink; }
    };

    const Silent g_silent;

    void unit_without_fault(benchmark::State& state) {
        for (auto _ : state) {
            const auto outcome = err::execution_unit({.name = "Bench"}, [] { benchmark::DoNotOptimize(g_sink); });
            benchmark::DoNotOptimize(outcome.faulted());
        }
    }

    void unit_with_contained_fault(benchmark::State& state) {
        for (auto _ : state) {
            const auto outcome = err::execution_unit({.name = "Bench", .policy = &g_silent}, [] { err::raise(Code::failed); });
            benchmark::DoNotOptimize(outcome.faulted());
        }
    }

    void silenced_report(benchmark::State& state) {
        const auto outcome = err::execution_unit({.name = "Bench", .policy = &g_silent}, [&] {
            for (auto _ : state)
                err::report(Code::failed, "message {}", 42);
        });
        benchmark::DoNotOptimize(outcome.contamination());
    }

    void written_report(benchmark::State& state) {
        const err::SinkRegistration registration = err::add_report_sink(std::make_shared<NullSink>());
        for (auto _ : state)
            err::report(Code::failed, "message {}", 42);
    }
}

BENCHMARK(unit_without_fault);
BENCHMARK(unit_with_contained_fault);
BENCHMARK(silenced_report);
BENCHMARK(written_report);
#endif
