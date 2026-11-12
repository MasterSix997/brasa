#include "policy.hpp"

#include <brasa_error/fault/context.hpp>
#include <brasa_error/fault/detail/transport.hpp>

#include <algorithm>
#include <atomic>

namespace brasa::err {
    namespace {
        std::atomic<const FaultPolicy*> g_process_policy{nullptr};
    }

    void set_process_policy(const FaultPolicy* policy) noexcept {
        g_process_policy.store(policy, std::memory_order_release);
    }

    const FaultPolicy* process_policy() noexcept {
        return g_process_policy.load(std::memory_order_acquire);
    }

    Resolution default_resolution(const PolicyQuery& query) noexcept {
        return Resolution{.required = query.min_scope, .report = true, .debug_break = query.fault.has_value()};
    }
}

namespace brasa::err::detail {
    Resolution resolve(const PolicyQuery& query) noexcept {
        const FaultPolicy* policy = nullptr;
        for (const ContextFrame* frame = top_frame(); frame && !policy; frame = frame->parent)
            policy = frame->policy;

        if (!policy)
            policy = process_policy();

        Resolution resolution = policy ? policy->resolve(query) : default_resolution(query);
        resolution.required = std::max(resolution.required, query.min_scope);
        return resolution;
    }
}
