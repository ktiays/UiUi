//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Animation/ViewAnimation/ViewAnimation.h"
#include <functional>

namespace uiui::detail {
// UIViewSpringAnimationBehavior: a spring described by its damping ratio and response
// (+behaviorWithDampingRatio:response:).
struct SpringAnimationBehavior {
    double dampingRatio = 1;
    double response = 0.5;
};

ViewAnimation animateUsingSpringBehavior(
    SpringAnimationBehavior behavior,
    bool tracking,
    const std::function<void()> &animations,
    ViewAnimation::Completion completion = {}
);

ViewAnimation animateUsingSpringWithDampingRatio(
    double dampingRatio,
    double response,
    bool tracking,
    const std::function<void()> &animations,
    ViewAnimation::Completion completion = {}
);
} // namespace uiui::detail
