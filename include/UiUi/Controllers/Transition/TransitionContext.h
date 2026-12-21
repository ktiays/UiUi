//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/Transition/TransitionTypes.h"
#include "UiUi/Views/View/View.h"
#include <functional>

namespace uiui {
class ViewController;
class TransitionCoordinator;
class AnimatedTransitioning;
class InteractiveTransitioning;
class TransitionView;

// A single transition. All access is confined to the owning UI thread.
class TransitionContext : public std::enable_shared_from_this<TransitionContext> {
    public:
    using ProgressAnimation = std::function<void(double)>;

    std::shared_ptr<ViewController> viewControllerForKey(TransitionKey key) const;

    std::shared_ptr<View> viewForKey(TransitionKey key) const;

    std::shared_ptr<View> containerView() const;

    ipr::Rect initialFrameForViewController(const std::shared_ptr<ViewController> &controller) const;

    ipr::Rect finalFrameForViewController(const std::shared_ptr<ViewController> &controller) const;

    TransitionOperation operation() const {
        return operation_;
    }

    TransitionState state() const {
        return state_;
    }

    bool isAnimated() const {
        return animated_;
    }

    // An interactively started transition reports interactive from preparation onward so delegates
    // such as willShow observe it immediately.
    bool isInteractive() const {
        return state_ == TransitionState::Interactive ||
               (state_ == TransitionState::Preparing && initiallyInteractive_);
    }

    bool initiallyInteractive() const {
        return initiallyInteractive_;
    }

    bool transitionWasCancelled() const {
        return cancelled_;
    }

    bool isCompleted() const {
        return state_ == TransitionState::Completed;
    }

    double percentComplete() const {
        return progress_;
    }

    double transitionDuration() const {
        return duration_;
    }

    std::shared_ptr<TransitionCoordinator> coordinator() const {
        return coordinator_;
    }

    // Explicit sampling replaces implicit property animation. The same callback is
    // sampled forwards, backwards and during interactive scrubbing.
    void startAnimation();

    void animate(double duration, ProgressAnimation animation);

    void pauseInteractiveTransition();

    void updateInteractiveTransition(double progress);

    void finishInteractiveTransition(double completionSpeed = 1);

    void cancelInteractiveTransition(double completionSpeed = 1);

    void completeTransition(bool didComplete);

    private:
    friend class ViewController;
    friend class TransitionView;
    friend class TransitionCoordinator;
    friend class NavigationTransitionAnimator;
    friend class NavigationInteractionController;

    TransitionContext() = default;

    void start();

    bool advance(double timestamp);

    void settle(bool cancelled, double speed);

    void trackInteractiveTransition(double progress);

    void applyProgress(double progress);

    std::weak_ptr<ViewController> from_;
    std::weak_ptr<ViewController> to_;
    std::shared_ptr<View> fromView_;
    std::shared_ptr<View> toView_;
    std::weak_ptr<TransitionView> container_;
    ipr::Rect containerBounds_;
    ipr::Rect fromInitial_;
    ipr::Rect fromFinal_;
    ipr::Rect toInitial_;
    ipr::Rect toFinal_;
    TransitionOperation operation_ = TransitionOperation::Replace;
    TransitionState state_ = TransitionState::Preparing;
    bool animated_ = false;
    bool fromInteraction_ = true;
    bool toInteraction_ = true;
    bool initiallyInteractive_ = false;
    bool cancelled_ = false;
    bool sampling_ = false;
    bool animationStarted_ = false;
    double progress_ = 0;
    double duration_ = 0;
    double startTime_ = -1;
    double startProgress_ = 0;
    double endProgress_ = 1;
    double speed_ = 1;
    // The system navigation animator uses an independent fluid progress spring.
    // Explicit sampling and custom animators retain their existing timeline contract.
    bool usesNavigationSpring_ = false;
    double navigationVelocity_ = 0;
    std::optional<double> trackedNavigationProgress_;
    uint64_t timelineRevision_ = 0;
    ProgressAnimation animation_;
    // The system navigation animator's own completion, as the completion block UIKit's parallax animator
    // adds to its property animator: it runs before the context completes, while the transition's
    // temporary composition still holds the views.
    std::function<void(bool)> animatorCompletion_;
    std::weak_ptr<AnimatedTransitioning> animator_;
    std::weak_ptr<InteractiveTransitioning> interactor_;
    std::shared_ptr<TransitionCoordinator> coordinator_;

    std::function<void(bool)> completion_;

    std::function<void(bool)> didComplete_;
};
} // namespace uiui
