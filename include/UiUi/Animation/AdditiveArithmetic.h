//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <concepts>

namespace uiui {
// Specialize this trait when a value uses named arithmetic instead of operators.
// A default-constructed value must be the additive identity.
template <typename T> struct AdditiveArithmetic {
    static T zero() {
        return T{};
    }

    static T add(const T &lhs, const T &rhs) {
        return lhs + rhs;
    }

    static T subtract(const T &lhs, const T &rhs) {
        return lhs - rhs;
    }

    static void addAssign(T &lhs, const T &rhs) {
        lhs += rhs;
    }
};
} // namespace uiui
