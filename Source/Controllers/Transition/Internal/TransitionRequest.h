//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/Transition/AnimatedTransitioning.h"

namespace uiui {
// The owner retains execution resources. Context uses weak references back to
// animator/interactor so a custom animator may safely retain its context.
struct TransitionRequest {
    std::shared_ptr<TransitionContext> context_;
    std::shared_ptr<AnimatedTransitioning> animator_;
    std::shared_ptr<InteractiveTransitioning> interactor_;
};
} // namespace uiui
