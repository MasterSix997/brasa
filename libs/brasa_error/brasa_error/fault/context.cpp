#include "context.hpp"

#include <brasa_core/string.hpp>
#include <brasa_core/string_view.hpp>
#include <brasa_error/fault/detail/transport.hpp>

#include <cstdlib>

namespace brasa::err::detail {
    namespace {
        thread_local ContextFrame* t_top = nullptr;

        void append_path(String& out, const ContextFrame* frame) {
            if (!frame)
                return;

            append_path(out, frame->parent);
            if (!out.empty())
                out += " > ";

            out += frame->name.empty() ? StringView("<unnamed>") : frame->name;
        }
    }

    void push_frame(ContextFrame& frame) noexcept {
        frame.parent = t_top;
        t_top = &frame;
    }

    void pop_frame(const ContextFrame& frame) noexcept {
        // A frame closed out of order would leave dangling frames on the stack; nothing sensible can follow.
        if (t_top != &frame)
            std::abort();

        t_top = frame.parent;
    }

    ContextFrame* top_frame() noexcept {
        return t_top;
    }

    void contaminate_frames() noexcept {
        for (ContextFrame* frame = t_top; frame; frame = frame->parent)
            ++frame->contamination;
    }
}

namespace brasa::err {
    String context_path() {
        String out;
        detail::append_path(out, detail::top_frame());
        return out;
    }
}
