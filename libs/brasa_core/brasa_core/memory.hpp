#pragma once
#include <memory>

namespace brasa::memory {
    template<typename T>
    using Box = std::unique_ptr<T>;

    template<typename T, typename... Args>
    Box<T> make_box(Args&&... args) {
        return std::make_unique<T>(std::forward<Args>(args)...);
    }
}
