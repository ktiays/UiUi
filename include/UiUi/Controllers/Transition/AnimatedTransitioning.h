//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/Transition/TransitionContext.h"

namespace uiui {
class AnimatedTransitioning {
    public:
    virtual ~AnimatedTransitioning() = default;

    virtual double transitionDuration(const TransitionContext &context) const = 0;

    virtual void animateTransition(const std::shared_ptr<TransitionContext> &context) = 0;

    virtual void animationEnded(bool completed) {}
};

class InteractiveTransitioning {
    public:
    virtual ~InteractiveTransitioning() = default;

    virtual bool wantsInteractiveStart() const {
        return true;
    }

    virtual void startInteractiveTransition(const std::shared_ptr<TransitionContext> &context) = 0;
};
} // namespace uiui
