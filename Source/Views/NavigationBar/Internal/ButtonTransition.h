//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Animation/Spring.h"
#include <array>

namespace uiui::detail::navigationBar {
struct SpringValue {
    double value = 0;
    double velocity = 0;
    double target = 0;

    void reset(double next) {
        value = target = next;
        velocity = 0;
    }

    bool advance(const Spring &spring, double delta) {
        spring.update(value, velocity, target, delta);
        if (std::abs(value - target) < 0.0001 && std::abs(velocity) < 0.001) {
            reset(target);
            return false;
        }
        return true;
    }
};
} // namespace uiui::detail::navigationBar
