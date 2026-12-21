//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <cstdint>

namespace uiui {
// Corners of a rectangle, as CACornerMask: MinXMinY is the top left corner in UiUi's top-down
// coordinates.
enum class CornerMask : uint8_t {
    None = 0,
    MinXMinY = 1,
    MaxXMinY = 2,
    MinXMaxY = 4,
    MaxXMaxY = 8,
    Top = MinXMinY | MaxXMinY,
    Bottom = MinXMaxY | MaxXMaxY,
    All = 15
};

constexpr CornerMask operator|(CornerMask a, CornerMask b) {
    return static_cast<CornerMask>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}

constexpr CornerMask operator&(CornerMask a, CornerMask b) {
    return static_cast<CornerMask>(static_cast<uint8_t>(a) & static_cast<uint8_t>(b));
}

constexpr CornerMask &operator|=(CornerMask &a, CornerMask b) {
    return a = a | b;
}

constexpr bool contains(CornerMask mask, CornerMask corners) {
    return (mask & corners) == corners;
}
} // namespace uiui
