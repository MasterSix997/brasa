#pragma once
#include <brasa_core/stacktrace/stack_trace.hpp>

#include <memory>

namespace brasa::core {
    class ExternalStackTraceProvider final : public IStackTraceProvider {
    public:
        explicit ExternalStackTraceProvider(StackTrace trace)
            : m_trace(std::move(trace))
        {}

        [[nodiscard]] StackTrace capture() const override {
            return m_trace;
        }

    private:
        StackTrace m_trace;
    };

    class CompositeStackTraceProvider final : public IStackTraceProvider {
    public:
        void add_provider(std::shared_ptr<IStackTraceProvider> provider) {
            m_providers.emplace_back(std::move(provider));
        }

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