#pragma once
#include <brasa_stacktrace/stack_trace.hpp>

#include <iterator>
#include <memory>
#include <utility>
#include <vector>

namespace brasa::stacktrace {
    /// @brief Provides a stack trace that was captured elsewhere, such as by a script runtime.
    ///
    /// The trace is returned unchanged. The `source` of each frame is also kept, so it is not set to `StackFrameSource::External`.
    class ExternalStackTraceProvider final : public IStackTraceProvider {
    public:
        /// @param trace The trace to return. Its frames must already be ordered from newest to oldest.
        explicit ExternalStackTraceProvider(StackTrace trace)
            : m_trace(std::move(trace))
        {}

        /// @brief Returns a copy of the stored trace.
        [[nodiscard]] StackTrace capture() const override {
            return m_trace;
        }

    private:
        StackTrace m_trace;
    };

    /// @brief Joins the traces of several providers into one, such as a native and a script stack.
    ///
    /// The frames of each provider stay together, in the order in which the providers were added.
    /// To keep the newest frame first, add the provider with the newest frames first.
    ///
    /// @note Thread safety: `add_provider()` requires exclusive access to the composite.
    /// `capture()` can run on several threads at the same time if the `capture()` of every added provider can.
    class CompositeStackTraceProvider final : public IStackTraceProvider {
    public:
        /// @brief Adds a provider, whose frames come after those of the providers already added.
        ///
        /// @param provider Called on every `capture()`. If null, it is ignored.
        void add_provider(std::shared_ptr<IStackTraceProvider> provider) {
            m_providers.emplace_back(std::move(provider));
        }

        /// @brief Calls `capture()` on every provider and joins the frames in the order in which the providers were added.
        ///
        /// @return An empty trace if there are no providers or none of them has frames.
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