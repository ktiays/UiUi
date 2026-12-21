//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Controllers/NavigationController/Internal/NavigationInteractionController.h"
#include "UiUi/Controllers/NavigationController/NavigationController.h"
#include "UiUi/Application/Window.h"
#include <algorithm>
#include <cmath>

namespace uiui {
NavigationInteractionController::NavigationInteractionController(
    std::weak_ptr<NavigationController> navigation
)
    : navigation_(std::move(navigation)), gesture_(std::make_shared<NavigationPopGestureRecognizer>()),
      contentGesture_(std::make_shared<NavigationContentPopGestureRecognizer>()) {
    contentGesture_->requireFailureOf(gesture_);
}

void NavigationInteractionController::setShouldReverseLayoutDirection(bool reverse) {
    direction_ = reverse ? -1 : 1;
    gesture_->setEdges(reverse ? ScreenEdge::Right : ScreenEdge::Left);
    contentGesture_->setRightToLeft(reverse);
}

void NavigationInteractionController::attach(const std::shared_ptr<View> &view) {
    gesture_->setEdges(direction_ < 0 ? ScreenEdge::Right : ScreenEdge::Left);

    gesture_->setMaximumNumberOfTouches(1);

    gesture_->setDelaysTouchesBegan(false);
    gesture_->setDelegate(gesture_);
    // The edge recognizer does not receive a touch that starts inside the visible navigation bar; such a
    // swipe is a content pop.
    gesture_->setShouldReceive([weakSelf = weak_from_this()](const PointerEvent &event) {
        const auto self = weakSelf.lock();
        const auto navigation = self ? self->navigation_.lock() : nullptr;
        const auto bar = navigation ? navigation->navigationBar() : nullptr;
        const auto window = bar ? bar->window() : nullptr;
        if (!bar || !window || bar->isHidden()) {
            return true;
        }
        const auto point = window->convertPointToView(event.location, bar);
        const auto size = bar->bounds().size;
        return !point || point->x < 0 || point->y < 0 || point->x >= size.width || point->y >= size.height;
    });

    const auto weakSelf = weak_from_this();

    gesture_->setShouldBegin([weakSelf] {
        auto self = weakSelf.lock();
        auto navigation = self ? self->navigation_.lock() : nullptr;
        return navigation && navigation->canBeginInteractivePop() &&
               self->direction_ *
                       self->gesture_->translationInView(self->gesture_->view()).value_or(ipr::Point{}).x >=
                   0;
    });
    gesture_->addTarget(shared_from_this(), &NavigationInteractionController::handleEdgePop);
    if (gesture_->view() != view) {
        view->addGestureRecognizer(gesture_);
    }
    contentGesture_->setDelegate(contentGesture_);
    contentGesture_->setShouldBegin([weakSelf] {
        auto self = weakSelf.lock();
        auto navigation = self ? self->navigation_.lock() : nullptr;
        return navigation && navigation->canBeginInteractivePop() &&
               self->direction_ * self->contentGesture_->translationInView(self->contentGesture_->view())
                                      .value_or(ipr::Point{})
                                      .x >=
                   0;
    });
    contentGesture_->addTarget(shared_from_this(), &NavigationInteractionController::handleContentPop);
    if (contentGesture_->view() != view) {
        view->addGestureRecognizer(contentGesture_);
    }
}

void NavigationInteractionController::startInteractiveTransition(
    const std::shared_ptr<TransitionContext> &context
) {
    context_ = context;
    PercentDrivenInteractiveTransition::startInteractiveTransition(context);
}

void NavigationInteractionController::sample(bool first) {
    const double time = eventTimestamp_;

    const double displacement =
        std::max(
            0.0,
            direction_ * activeGesture_->translationInView(activeGesture_->view()).value_or(ipr::Point{}).x
        ) /
        totalDistance_;
    const double velocity = direction_ *
                            activeGesture_->velocityInView(activeGesture_->view()).value_or(ipr::Point{}).x /
                            totalDistance_;
    if (first) {
        previousTime_ = skipTime_ = time;
        previousDisplacement_ = displacement;
        previousVelocity_ = averageVelocity_ = velocity;
        previousAcceleration_ = averageAcceleration_ = 0;
        velocities_ = {velocity, 0, 0};
        accelerations_ = {};
        sampleCount_ = 1;
        edgeFlickPhase_ = true;
        return;
    }
    const double sinceLastEvent = time - skipTime_;
    skipTime_ = time;
    if (!(sinceLastEvent >= 0.01 || (sinceLastEvent > 0.001 && previousDisplacement_ != displacement))) {
        return;
    }
    const double interval = time - previousTime_;
    if (interval <= 0) {
        return;
    }
    const unsigned index = sampleCount_ % 3;
    const double count = std::min(sampleCount_, 3u);

    averageVelocity_ = (velocity + averageVelocity_ * count - (sampleCount_ >= 3 ? velocities_[index] : 0)) /
                       std::min(sampleCount_ + 1, 3u);
    if (std::abs(averageVelocity_) < 1.5) {
        edgeFlickPhase_ = false;
    }
    const double acceleration = std::clamp(
        (velocity - previousVelocity_) / interval, previousAcceleration_ - 5, previousAcceleration_ + 5
    );
    averageAcceleration_ =
        (acceleration + averageAcceleration_ * count - (sampleCount_ >= 3 ? accelerations_[index] : 0)) /
        std::min(sampleCount_ + 1, 3u);
    velocities_[index] = velocity;
    accelerations_[index] = acceleration;
    previousVelocity_ = velocity;
    previousAcceleration_ = acceleration;
    previousDisplacement_ = displacement;
    previousTime_ = time;
    ++sampleCount_;
}

void NavigationInteractionController::handleEdgePop(NavigationPopGestureRecognizer &gesture) {
    handleGesture(gesture_, gesture.timestamp());
}

void NavigationInteractionController::handleContentPop(NavigationContentPopGestureRecognizer &gesture) {
    handleGesture(contentGesture_, gesture.timestamp());
}

void NavigationInteractionController::handleGesture(
    const std::shared_ptr<PanGestureRecognizer> &gesture, double timestamp
) {
    if (gesture->state() == GestureState::Began) {
        activeGesture_ = gesture;
    }
    if (activeGesture_ != gesture) {
        return;
    }
    eventTimestamp_ = timestamp;
    auto navigation = navigation_.lock();

    if (!navigation) {
        return;
    }
    switch (activeGesture_->state()) {
        case GestureState::Began: {
            hasChanged_ = false;
            gestureProgress_ = 0;
            totalDistance_ = activeGesture_->view()->bounds().size.width;
            if (totalDistance_ <= 0) {
                return;
            }
            setCompletionSpeed(1);
            navigation->beginInteractivePop();
            sample(true);
            break;
        }
        case GestureState::Changed: {
            hasChanged_ = true;
            auto context = context_.lock();
            if (!context || !context->isInteractive()) {
                return;
            }
            gestureProgress_ = std::clamp(
                direction_ *
                    activeGesture_->translationInView(activeGesture_->view()).value_or(ipr::Point{}).x /
                    totalDistance_,
                0.0,
                .999
            );
            context->trackInteractiveTransition(gestureProgress_);
            sample(false);
            break;
        }
        case GestureState::Ended: {
            auto context = context_.lock();
            if (!context || !context->isInteractive()) {
                return;
            }
            sample(false);
            const double duration = context->transitionDuration();
            const double progress = gestureProgress_;
            const double prediction =
                progress + duration * averageVelocity_ + duration * duration * averageAcceleration_ * 0.5;
            const bool shouldFinish =
                hasChanged_ && (sampleCount_ >= 3 ? prediction > std::min(187.5 / totalDistance_, 0.5)
                                                  : averageVelocity_ > 0);
            if (context->usesNavigationSpring_) {
                const double velocity = sampleCount_ >= 3
                                            ? previousVelocity_
                                            : direction_ *
                                                  activeGesture_->velocityInView(activeGesture_->view())
                                                      .value_or(ipr::Point{})
                                                      .x /
                                                  totalDistance_;
                context->navigationVelocity_ = velocity * (edgeFlickPhase_ ? 4.25 : 1);
                setCompletionSpeed(1);
                if (shouldFinish) {
                    finish();
                } else {
                    cancel();
                }
                break;
            }
            const double distance = shouldFinish ? 1 - progress : progress;
            const double speed = std::max(distance, duration * std::abs(previousVelocity_));
            setCompletionSpeed(std::max(speed, 0.001));
            if (shouldFinish) {
                finish();
            } else {
                cancel();
            }
            break;
        }
        case GestureState::Cancelled:
            cancel();
            break;
        default:
            break;
    }
}
} // namespace uiui
