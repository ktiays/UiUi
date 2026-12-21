//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include <cstdint>

namespace uiui {
enum class ControlState : uint64_t {
    Normal = 0,
    Highlighted = 1 << 0,
    Disabled = 1 << 1,
    Selected = 1 << 2,
    Focused = 1 << 3
};

constexpr ControlState operator|(ControlState a, ControlState b) {
    return static_cast<ControlState>(static_cast<uint64_t>(a) | static_cast<uint64_t>(b));
}
} // namespace uiui
