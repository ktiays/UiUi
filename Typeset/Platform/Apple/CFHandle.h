//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <CoreFoundation/CoreFoundation.h>
#include <utility>

namespace typeset::detail {
// Owns one Core Foundation reference.
template <typename T> class CFHandle {
    public:
    explicit CFHandle(T value = nullptr) : value_(value) {}

    ~CFHandle() {
        if (value_) {
            CFRelease(value_);
        }
    }

    CFHandle(const CFHandle &) = delete;

    CFHandle &operator=(const CFHandle &) = delete;

    CFHandle(CFHandle &&other) noexcept : value_(std::exchange(other.value_, nullptr)) {}

    CFHandle &operator=(CFHandle &&other) noexcept {
        if (this != &other) {
            if (value_) {
                CFRelease(value_);
            }
            value_ = std::exchange(other.value_, nullptr);
        }
        return *this;
    }

    T get() const {
        return value_;
    }

    T release() {
        return std::exchange(value_, nullptr);
    }

    explicit operator bool() const {
        return value_ != nullptr;
    }

    private:
    T value_;
};

std::string stringFromCF(CFStringRef string);
} // namespace typeset::detail
