#pragma once
#include <brasa_stacktrace/stack_trace.hpp>

#include <memory>

namespace brasa::stacktrace {
    /// @brief Serves a trace supplied by the caller instead of capturing a live stack.
    ///
    /// Keeps the supplied frame order and source tags. Use it to pass a trace collected elsewhere through `IStackTraceProvider`.
    class ExternalStackTraceProvider final : public IStackTraceProvider {
    public:
        explicit ExternalStackTraceProvider(StackTrace trace)
            : m_trace(std::move(trace))
        {}

        /// @brief Returns an independent copy of the stored trace.
        ///
        /// @note Cost: copies the frames and their strings on each call.
        [[nodiscard]] StackTrace capture() const override {
            return m_trace;
        }

    private:
        StackTrace m_trace;
    };

    /// @brief Combines traces from several providers, such as native and script stacks.
    ///
    /// Each provider's frames stay together. To represent a single stack, register the provider for the newest frames first,
    /// followed by the providers for older frames.
    ///
    /// @note Thread safety: synchronize `add_provider()` with other access to the composite.
    /// Concurrent captures also require the registered providers to support concurrent capture.
    class CompositeStackTraceProvider final : public IStackTraceProvider {
    public:
        /// @brief Registers a provider for subsequent captures.
        ///
        /// The composite shares ownership of the provider, so the caller can release its own reference.
        /// Null registrations are skipped during capture.
        void add_provider(std::shared_ptr<IStackTraceProvider> provider) {
            m_providers.emplace_back(std::move(provider));
        }

        /// @brief Captures from the registered providers and joins their frames in registration order.
        ///
        /// Calls each non-null provider on every capture. Returns an empty trace if none supplies frames.
        [[nodiscard]] StackTrace capture() const override {
            StackTrace combined;

            for (const auto& provider : m_providers) {
                if (!provider) {
                    continue;
                }

                auto partial = provider->capture();

                combined.frames.insert(
                    combined.frames.end(),
                    std::make_move_iterator(partial.frames.begin()),
                    std::make_move_iterator(partial.frames.end())
                );
            }

            return combined;
        }

    private:
        std::vector<std::shared_ptr<IStackTraceProvider>> m_providers;
    };
}