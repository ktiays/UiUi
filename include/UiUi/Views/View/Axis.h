//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

namespace uiui {

// A set of layout axes, UIAxis.
enum class Axis : unsigned {
    Neither = 0,
    Horizontal = 1 << 0,
    Vertical = 1 << 1,
    Both = Horizontal | Vertical
};

constexpr Axis operator|(Axis a, Axis b) {
    return static_cast<Axis>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

constexpr Axis operator&(Axis a, Axis b) {
    return static_cast<Axis>(static_cast<unsigned>(a) & static_cast<unsigned>(b));
}

constexpr Axis &operator|=(Axis &a, Axis b) {
    a = a | b;
    return a;
}

constexpr bool contains(Axis set, Axis axis) {
    return (set & axis) == axis && axis != Axis::Neither;
}

} // namespace uiui
