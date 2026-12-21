//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Interactions/FlexInteraction/FlexAnimation.h"
#include <cmath>

namespace uiui {
void FlexAnimation::reset() {
    values_ = {1, 1, 0, 0};
    velocities_ = {};
    targets_ = {1, 1, 0, 0};
}

// Retargets the running spring while preserving the current presented values and velocities.
bool FlexAnimation::retarget(const FlexUpdate &target, const Spring &spring, double retargetImpulse) {
    const std::array<double, 4> targets{
        target.scale.x, target.scale.y, target.translation.x, target.translation.y
    };
    bool changed = false;
    for (size_t i = 0; i < 4; ++i) {
        if (targets[i] == targets_[i]) {
            continue;
        }
        changed = true;
        if (retargetImpulse > 0) {
            velocities_[i] += (targets[i] - targets_[i]) * (retargetImpulse * spring.stiffness());
        }
        targets_[i] = targets[i];
    }
    spring_ = spring;
    return changed;
}

bool FlexAnimation::advance(double interval) {
    bool settled = true;
    for (size_t i = 0; i < 4; ++i) {
        spring_.update(values_[i], velocities_[i], targets_[i], interval);
        const bool rests = std::abs(values_[i] - targets_[i]) < .00001 && std::abs(velocities_[i]) < .0001;
        if (rests) {
            // Land exactly on the target: a settled component otherwise keeps drifting by
            // sub-epsilon amounts every tick, which consumers see as a changed output forever.
            values_[i] = targets_[i];
            velocities_[i] = 0;
        }
        settled &= rests;
    }
    return settled;
}

FlexUpdate FlexAnimation::output() const {
    return {{values_[0], values_[1]}, {values_[2], values_[3]}, false};
}

bool FlexAnimation::isSettled() const {
    const std::array<double, 4> identity{1, 1, 0, 0};
    for (size_t i = 0; i < 4; ++i) {
        if (std::abs(values_[i] - identity[i]) >= .0001 || std::abs(velocities_[i]) >= .001) {
            return false;
        }
    }
    return true;
}
} // namespace uiui
