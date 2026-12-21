//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Controllers/Transition/TransitionContext.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Controllers/Transition/AnimatedTransitioning.h"
#include "UiUi/Controllers/Transition/TransitionCoordinator.h"
#include "Source/Controllers/Transition/Internal/TransitionView.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace uiui {
std::shared_ptr<ViewController> TransitionContext::viewControllerForKey(TransitionKey key) const {
    return key == TransitionKey::From ? from_.lock() : to_.lock();
}

std::shared_ptr<View> TransitionContext::viewForKey(TransitionKey key) const {
    return key == TransitionKey::From ? fromView_ : toView_;
}

std::shared_ptr<View> TransitionContext::containerView() const {
    return container_.lock();
}

ipr::Rect
TransitionContext::initialFrameForViewController(const std::shared_ptr<ViewController> &controller) const {
    if (controller && controller == from_.lock()) {
        return fromInitial_;
    }
    if (controller && controller == to_.lock()) {
        return toInitial_;
    }
    return {};
}

ipr::Rect
TransitionContext::finalFrameForViewController(const std::shared_ptr<ViewController> &controller) const {
    if (controller && controller == from_.lock()) {
        return fromFinal_;
    }
    if (controller && controller == to_.lock()) {
        return toFinal_;
    }
    return {};
}

void TransitionContext::start() {
    if (isCompleted()) {
        return;
    }
    state_ = initiallyInteractive_ ? TransitionState::Interactive : TransitionState::Running;
    if (state_ == TransitionState::Interactive) {
        if (auto interactor = interactor_.lock()) {
            interactor->startInteractiveTransition(shared_from_this());
        }
    } else {
        startAnimation();
    }
}

void TransitionContext::startAnimation() {
    if (animationStarted_ || isCompleted()) {
        return;
    }
    animationStarted_ = true;
    const auto animator = animator_.lock();
    if (animator) {
        animator->animateTransition(shared_from_this());
    }
}

void TransitionContext::animate(double duration, ProgressAnimation animation) {
    if (!std::isfinite(duration) || duration < 0 || !animation || animation_ || isCompleted()) {
        throw std::invalid_argument("A transition requires one finite nonnegative animation duration");
    }
    duration_ = animated_ ? duration : 0;
    animation_ = std::move(animation);
    applyProgress(0);
    if (state_ != TransitionState::Interactive) {
        if (duration_ == 0) {
            applyProgress(1);
            completeTransition(true);
        } else if (auto container = container_.lock()) {
            container->setNeedsAnimationUpdate();
        }
    }
}

void TransitionContext::applyProgress(double progress) {
    progress_ = progress;
    if (sampling_) {
        return;
    }
    sampling_ = true;
    try {
        const auto animation = animation_;
        if (animation) {
            animation(progress);
        }
        if (!isCompleted()) {
            coordinator_->sample(progress);
        }
    } catch (...) {
        sampling_ = false;
        throw;
    }
    sampling_ = false;
}

void TransitionContext::pauseInteractiveTransition() {
    if (isCompleted() || state_ == TransitionState::Preparing || !animation_) {
        return;
    }
    state_ = TransitionState::Interactive;
    fromView_->setUserInteractionEnabled(fromInteraction_);
    toView_->setUserInteractionEnabled(toInteraction_);
    cancelled_ = false;
    ++timelineRevision_;
    startTime_ = -1;
}

void TransitionContext::updateInteractiveTransition(double progress) {
    if (!std::isfinite(progress)) {
        throw std::invalid_argument("Transition progress must be finite");
    }
    if (state_ == TransitionState::Interactive) {
        trackedNavigationProgress_.reset();
        navigationVelocity_ = 0;
        startTime_ = -1;
        applyProgress(std::clamp(progress, 0.0, 1.0));
    }
}

void TransitionContext::trackInteractiveTransition(double progress) {
    if (!usesNavigationSpring_) {
        updateInteractiveTransition(progress);
        return;
    }
    if (state_ == TransitionState::Interactive) {
        trackedNavigationProgress_ = std::clamp(progress, 0.0, 1.0);
        if (auto container = container_.lock()) {
            container->setNeedsAnimationUpdate();
        }
    }
}

void TransitionContext::settle(bool cancelled, double speed) {
    if (!std::isfinite(speed) || speed <= 0) {
        throw std::invalid_argument("Completion speed must be positive");
    }
    if (state_ != TransitionState::Interactive) {
        return;
    }
    trackedNavigationProgress_.reset();
    cancelled_ = cancelled;
    state_ = cancelled ? TransitionState::Cancelling : TransitionState::Finishing;
    ++timelineRevision_;
    startProgress_ = progress_;
    endProgress_ = cancelled ? 0 : 1;
    speed_ = speed;
    startTime_ = -1;
    coordinator_->interactionChanged();
    if (isCompleted()) {
        return;
    }
    if (animation_) {
        if (duration_ == 0 ||
            (startProgress_ == endProgress_ && (!usesNavigationSpring_ || navigationVelocity_ == 0))) {
            applyProgress(endProgress_);
            completeTransition(!cancelled_);
        } else if (auto container = container_.lock()) {
            container->setNeedsAnimationUpdate();
        }
    }
}

void TransitionContext::finishInteractiveTransition(double speed) {
    settle(false, speed);
}

void TransitionContext::cancelInteractiveTransition(double speed) {
    settle(true, speed);
}

bool TransitionContext::advance(double timestamp) {
    if (!std::isfinite(timestamp) || isCompleted() ||
        (state_ == TransitionState::Interactive && !trackedNavigationProgress_) || !animation_) {
        return false;
    }
    if (usesNavigationSpring_) {
        const double delta = startTime_ < 0 ? 0 : std::max(0.0, timestamp - startTime_);
        startTime_ = timestamp;
        const auto revision = timelineRevision_;
        const bool tracking = state_ == TransitionState::Interactive;
        const bool continuing = state_ == TransitionState::Finishing || state_ == TransitionState::Cancelling;
        const auto spring = Spring::fromResponse(tracking ? .08 : .3, tracking || continuing ? .85 : 1);
        const double target = tracking ? *trackedNavigationProgress_ : endProgress_;
        double value = progress_;
        spring.update(value, navigationVelocity_, target, delta * (tracking ? 1 : speed_));
        // End the spring and complete the transition once (target - value)^2 + (velocity * c/k)^2
        // settles within 0.001^2.
        const double distance = target - value;
        const double scaledVelocity = navigationVelocity_ * (spring.damping() / spring.stiffness());
        const bool settled = distance * distance + scaledVelocity * scaledVelocity <= .001 * .001;
        applyProgress(settled ? target : value);
        if (isCompleted() || revision != timelineRevision_) {
            return !isCompleted();
        }
        if (settled) {
            navigationVelocity_ = 0;
            if (tracking) {
                startTime_ = -1;
                return false;
            }
            if (!isCompleted() && revision == timelineRevision_ && state_ != TransitionState::Interactive) {
                completeTransition(!cancelled_);
            }
        }
        return !isCompleted();
    }
    if (startTime_ < 0) {
        startTime_ = timestamp;
    }
    const auto revision = timelineRevision_;
    const double distance = std::abs(endProgress_ - startProgress_);
    const double elapsed = std::max(0.0, timestamp - startTime_);
    const double travelled = duration_ > 0 ? elapsed * speed_ / duration_ : distance;
    const double fraction = distance > 0 ? std::min(1.0, travelled / distance) : 1;
    applyProgress(startProgress_ + (endProgress_ - startProgress_) * fraction);
    if (fraction == 1 && !isCompleted() && revision == timelineRevision_ &&
        state_ != TransitionState::Interactive) {
        completeTransition(!cancelled_);
    }
    return !isCompleted();
}

void TransitionContext::completeTransition(bool didComplete) {
    if (isCompleted()) {
        return;
    }
    const auto lifetime = shared_from_this();
    if (auto animatorCompletion = std::move(animatorCompletion_)) {
        animatorCompletion_ = {};
        animatorCompletion(didComplete && !cancelled_);
        if (isCompleted()) {
            return;
        }
    }
    const bool interactive = state_ == TransitionState::Interactive;
    cancelled_ = cancelled_ || !didComplete;
    state_ = TransitionState::Completed;
    if (interactive) {
        coordinator_->interactionChanged();
    }
    auto completion = std::move(completion_);
    auto animator = animator_.lock();
    animator_.reset();
    animation_ = {};
    interactor_.reset();
    if (completion) {
        completion(!cancelled_);
    }
    coordinator_->complete();
    if (animator) {
        animator->animationEnded(!cancelled_);
    }
    auto finalCompletion = std::move(didComplete_);
    if (finalCompletion) {
        finalCompletion(!cancelled_);
    }
}
} // namespace uiui
