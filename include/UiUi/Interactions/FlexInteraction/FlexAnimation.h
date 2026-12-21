//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Interactions/FlexInteraction/FlexUpdate.h"
#include "UiUi/Animation/Spring.h"
#include <array>

namespace uiui {
// Explicit scale/drift springs shared by interactions and externally driven components. As UIKit's
// animatable properties, a retarget acts from the time it is made on: the value at that time is
// the previous trajectory's, and the new target and spring shape the motion after it.
class FlexAnimation {
    public:
    void reset();

    // Sets the targets the springs move toward from now on, with `spring`. `retargetImpulse`: when a
    // target changes, its component's velocity grows by the change times the impulse times the spring's
    // stiffness, as AnimationKit's retarget does. Returns whether a target changed.
    bool retarget(const FlexUpdate &target, const Spring &spring, double retargetImpulse = 0);

    // Moves the springs `interval` seconds toward the current targets. Returns whether every
    // component rests on its target.
    bool advance(double interval);

    FlexUpdate output() const;

    bool isSettled() const;

    private:
    std::array<double, 4> values_{1, 1, 0, 0};
    std::array<double, 4> velocities_{};
    std::array<double, 4> targets_{1, 1, 0, 0};
    Spring spring_ = Spring::fromResponse(0.4, 1);
};
} // namespace uiui
