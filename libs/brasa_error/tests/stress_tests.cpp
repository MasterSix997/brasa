#include <gtest/gtest.h>

#include "error_domains.hpp"
#include "fault_fixtures.hpp"

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace brasa;
using namespace brasa::err::testing;

namespace {
    constexpr int THREADS = 4;
    constexpr int ROUNDS = 300;

    class CountingSink final : public err::ReportSink {
    public:
        void write(const err::ReportEvent& event) noexcept override {
            if (event.kind == err::ReportKind::Fault)
                faults.fetch_add(1, std::memory_order_relaxed);
            else if (event.kind == err::ReportKind::Report)
                reports.fetch_add(1, std::memory_order_relaxed);
        }

        std::atomic<int> faults{0};
        std::atomic<int> reports{0};
    };

    template<typename Body>
    void run_on_threads(Body body) {
        std::vector<std::thread> threads;
        for (int index = 0; index < THREADS; ++index)
            threads.emplace_back(body, index);

        for (std::thread& thread : threads)
            thread.join();
    }
}

TEST(Stress, ConcurrentRaisesAndReports_StayOnTheirThread) {
    const auto sink = std::make_shared<CountingSink>();
    const err::SinkRegistration registration = err::add_report_sink(sink);
    std::atomic<int> wrong_outcomes{0};

    run_on_threads([&](int index) {
        const std::string name = "Worker" + std::to_string(index);
        for (int round = 0; round < ROUNDS; ++round) {
            const auto outcome = err::execution_unit({.name = name}, [&] {
                err::ContextScope scope("Job");
                if (err::context_path() != name + " > Job")
                    wrong_outcomes.fetch_add(1, std::memory_order_relaxed);

                err::report(ParseCode::invalid, "round {}", round);
                err::raise(ParseCode::invalid);
            });
            if (!outcome.faulted() || outcome.contamination() != 2)
                wrong_outcomes.fetch_add(1, std::memory_order_relaxed);
        }
    });

    EXPECT_EQ(wrong_outcomes.load(), 0);
    EXPECT_EQ(sink->faults.load(), THREADS * ROUNDS);
    EXPECT_EQ(sink->reports.load(), THREADS * ROUNDS);
}

TEST(Stress, SinksRegisteredWhileReporting_NeverMissOrCrash) {
    const auto stable = std::make_shared<CountingSink>();
    const err::SinkRegistration stable_registration = err::add_report_sink(stable);
    std::atomic<bool> done{false};

    std::thread churn([&] {
        while (!done.load(std::memory_order_acquire)) {
            err::SinkRegistration temporary = err::add_report_sink(std::make_shared<CountingSink>());
            temporary.reset();
        }
    });

    run_on_threads([](int) {
        for (int round = 0; round < ROUNDS; ++round)
            err::report(ParseCode::invalid);
    });
    done.store(true, std::memory_order_release);
    churn.join();

    EXPECT_EQ(stable->reports.load(), THREADS * ROUNDS);
}

TEST(Stress, ProcessPolicySwappedWhileRaising_KeepsEveryFaultContained) {
    const err::SinkRegistration silence_stderr = err::add_report_sink(std::make_shared<CountingSink>());
    const FixedPolicy quiet({.report = false});
    const FixedPolicy loud({.report = true});
    std::atomic<bool> done{false};
    std::atomic<int> uncontained{0};

    std::thread swapper([&] {
        bool use_quiet = false;
        while (!done.load(std::memory_order_acquire)) {
            err::set_process_policy(use_quiet ? &quiet : &loud);
            use_quiet = !use_quiet;
        }
    });

    run_on_threads([&](int) {
        for (int round = 0; round < ROUNDS; ++round) {
            const auto outcome = err::execution_unit({.name = "Swap"}, [] { err::raise(ParseCode::invalid); });
            if (!outcome.faulted())
                uncontained.fetch_add(1, std::memory_order_relaxed);
        }
    });
    done.store(true, std::memory_order_release);
    swapper.join();
    err::set_process_policy(nullptr);

    EXPECT_EQ(uncontained.load(), 0);
}
