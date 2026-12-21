//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Controllers/Transition/AnimatedTransitioning.h"

namespace uiui {
class DefaultTransitionAnimator final : public AnimatedTransitioning {
    public:
    double transitionDuration(const TransitionContext &context) const override;
    void animateTransition(const std::shared_ptr<TransitionContext> &context) override;
};
} // namespace uiui
