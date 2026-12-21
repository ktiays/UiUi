//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/Transition/TransitionTypes.h"
#include "UiUi/Views/View/View.h"

namespace uiui {
class ViewController;
class TransitionView;
class AnimatedTransitioning;

// Lives throughout presentation, including the interval between transitions.
class PresentationController : public std::enable_shared_from_this<PresentationController> {
    public:
    PresentationController(
        std::shared_ptr<ViewController> presented,
        std::shared_ptr<ViewController> presenting,
        PresentationStyle style = PresentationStyle::Custom
    );

    virtual ~PresentationController() = default;

    std::shared_ptr<ViewController> presentedViewController() const {
        return presented_.lock();
    }

    std::shared_ptr<ViewController> presentingViewController() const {
        return presenting_.lock();
    }

    std::shared_ptr<View> containerView() const;

    virtual std::shared_ptr<View> presentedView() const;

    virtual ipr::Rect frameOfPresentedViewInContainerView() const;

    virtual bool shouldRemovePresentersView() const;

    virtual void presentationTransitionWillBegin() {}

    virtual void presentationTransitionDidEnd(bool completed) {}

    virtual void dismissalTransitionWillBegin() {}

    virtual void dismissalTransitionDidEnd(bool completed) {}

    virtual void containerViewWillLayoutSubviews() {}

    virtual void containerViewDidLayoutSubviews() {}

    virtual std::shared_ptr<AnimatedTransitioning> preferredAnimationController(bool presenting) {
        return nullptr;
    }

    // Whether the touches held when the presentation begins continue into customViewForTouchContinuation.
    // NO by default.
    bool shouldContinueTouchesOnTargetViewController() const {
        return shouldContinueTouchesOnTargetViewController_;
    }

    void setShouldContinueTouchesOnTargetViewController(bool continues) {
        shouldContinueTouchesOnTargetViewController_ = continues;
    }

    std::shared_ptr<View> customViewForTouchContinuation() const {
        return customViewForTouchContinuation_.lock();
    }

    void setCustomViewForTouchContinuation(const std::shared_ptr<View> &view) {
        customViewForTouchContinuation_ = view;
    }

    private:
    friend class ViewController;
    std::weak_ptr<ViewController> presented_;
    std::weak_ptr<ViewController> presenting_;
    std::shared_ptr<TransitionView> container_;
    std::weak_ptr<View> originalSuperview_;
    size_t originalIndex_ = 0;
    ipr::Rect originalPresenterFrame_;
    PresentationStyle style_;
    bool shouldContinueTouchesOnTargetViewController_ = false;
    std::weak_ptr<View> customViewForTouchContinuation_;
};
} // namespace uiui
