//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Controllers/Transition/AnimatedTransitioning.h"

namespace uiui {
class ParallaxTransitionCardView;
class ParallaxDimmingView;
class VisualEffectBackdropView;

// Each page travels in a temporary rounded card, the underlaid card with the parallax offset, and a
// dimming view between the cards fades with progress.
class NavigationTransitionAnimator final : public AnimatedTransitioning {
    public:
    explicit NavigationTransitionAnimator(bool shouldReverseLayoutDirection)
        : shouldReverseLayoutDirection_(shouldReverseLayoutDirection) {}

    double transitionDuration(const TransitionContext &) const override;

    void animateTransition(const std::shared_ptr<TransitionContext> &context) override;

    void animationEnded(bool completed) override;

    // The temporary composition, for inspection while a transition runs.
    const std::shared_ptr<ParallaxTransitionCardView> &containerFromView() const {
        return containerFromView_;
    }

    const std::shared_ptr<ParallaxTransitionCardView> &containerToView() const {
        return containerToView_;
    }

    const std::shared_ptr<ParallaxDimmingView> &contentDimmingView() const {
        return contentDimmingView_;
    }

    // The capture of what lies behind the container, taken for a top page whose background is not
    // a solid color; nothing otherwise.
    const std::shared_ptr<VisualEffectBackdropView> &captureBackdropView() const {
        return captureBackdropView_;
    }

    private:
    double gapBetweenViews() const;

    static double parallaxOffset(const TransitionContext &context);

    void animateOrCreatePropertyAnimatorForTransition(const std::shared_ptr<TransitionContext> &context);

    std::shared_ptr<ParallaxTransitionCardView> containerFromView_;
    std::shared_ptr<ParallaxTransitionCardView> containerToView_;
    std::shared_ptr<ParallaxDimmingView> contentDimmingView_;
    std::shared_ptr<VisualEffectBackdropView> captureBackdropView_;
    bool shouldReverseLayoutDirection_;
};
} // namespace uiui
