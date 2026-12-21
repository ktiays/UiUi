//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/ContextMenuPanController/ContextMenuPanController.h"
#include "Source/Menus/ContextMenu/Internal/ActionScrubbingHandoffGestureRecognizer/ActionScrubbingHandoffGestureRecognizer.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Gestures/ContinuousSelectionGestureRecognizer/ContinuousSelectionGestureRecognizer.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::contextMenu {
namespace {

const Spring panTrackingSpring = Spring::fromResponse(0.4, 0.8);
const Spring panDetentReturnSpring = Spring::fromResponse(0.5, 0.85);
const Spring panDismissalSpring = Spring::fromResponse(0.35, 0.85);

double rubberBandAxis(double value, double threshold) {
    if (threshold <= 0 || std::abs(value) <= 1e-9) {
        return 0;
    }
    const double magnitude =
        threshold * (1.0 - 1.0 / (1.0 + (std::abs(value) / threshold) *
                                            ContextMenuPanController::rubberbandingCoefficient));
    return std::copysign(magnitude, value);
}

} // namespace

bool ContextMenuPanController::Channel::advance(const Spring &spring, double delta, double tolerance) {
    if (delta > 0) {
        spring.update(value, velocity, target, delta);
    }
    if (std::abs(value - target) < tolerance && std::abs(velocity) < tolerance * 10) {
        value = target;
        velocity = 0;
        return false;
    }
    return true;
}

std::shared_ptr<ContextMenuPanController> ContextMenuPanController::create(
    const std::shared_ptr<View> &containerView, ContextMenuPanControllerDelegate *delegate
) {
    if (!containerView) {
        return nullptr;
    }
    std::shared_ptr<ContextMenuPanController> controller(new ContextMenuPanController(delegate));
    controller->attachToView(containerView);
    return controller;
}

ContextMenuPanController::ContextMenuPanController(ContextMenuPanControllerDelegate *delegate)
    : delegate_(delegate) {}

ContextMenuPanController::~ContextMenuPanController() {
    detach();
}

void ContextMenuPanController::attachToView(const std::shared_ptr<View> &containerView) {
    containerView_ = containerView;
    pan_ = std::make_shared<PanGestureRecognizer>();
    pan_->setCancelsTouchesInView(false);
    pan_->setMaximumNumberOfTouches(1);
    pan_->setHysteresis(10.0);
    pan_->setDelegate(shared_from_this());

    const auto weak = weak_from_this();
    pan_->setShouldReceive([weak](const PointerEvent &event) {
        const auto self = weak.lock();
        if (!self || !self->enabled_ || !self->delegate_) {
            return false;
        }
        if (event.phase == PointerPhase::Began) {
            // A fresh touch began after presentation, so the initial long-press touch is over.
            self->waitingForInitialTouchEnd_ = false;
        }
        const auto container = self->containerView_.lock();
        const auto window = container ? container->window() : nullptr;
        if (!container || !window) {
            return false;
        }
        const auto local = window->convertPointToView(event.location, container);
        if (!local) {
            return false;
        }
        return self->delegate_->panControllerShouldBeginAtLocation(*local, self->canSwipeDownToDismiss());
    });
    pan_->addTarget(shared_from_this(), &ContextMenuPanController::handlePan);
    containerView->addGestureRecognizer(pan_);
}

void ContextMenuPanController::detach() {
    delegate_ = nullptr;
    if (pan_) {
        if (const auto view = pan_->view()) {
            view->removeGestureRecognizer(pan_);
        }
        pan_.reset();
    }
}

void ContextMenuPanController::setEnabled(bool enabled) {
    enabled_ = enabled;
    if (enabled) {
        dismissing_ = false;
    }
    if (pan_) {
        pan_->setEnabled(enabled);
    }
}

void ContextMenuPanController::setWaitingForInitialTouchEnd(bool waiting) {
    waitingForInitialTouchEnd_ = waiting;
}

PanVisualState ContextMenuPanController::visualState() const {
    return {
        {offsetX_.value, offsetY_.value},
        scaleMultiplier_.value,
        std::clamp(menuCollapse_.value, 0.0, 1.0),
        dragging_
    };
}

ipr::Point ContextMenuPanController::rubberBandedTranslation(ipr::Point rawTranslation, bool canSwipeDown) {
    const double threshold = canSwipeDown ? swipeDownTearOffThreshold : scrubbingRubberbandThreshold;
    if (!canSwipeDown || rawTranslation.y < 0) {
        const double radius = std::hypot(rawTranslation.x, rawTranslation.y);
        if (radius <= 1e-9) {
            return {};
        }
        const double banded = rubberBandAxis(radius, threshold);
        return {banded * (rawTranslation.x / radius), banded * (rawTranslation.y / radius)};
    }
    return {rubberBandAxis(rawTranslation.x, threshold), rawTranslation.y};
}

double ContextMenuPanController::platterScaleMultiplierForTranslation(
    ipr::Point rubberBanded, double restingPlatterHeight
) {
    if (rubberBanded.y <= 0) {
        if (restingPlatterHeight <= upDragTargetHeight) {
            return 1.0;
        }
        const double denom = std::max(1.0, restingPlatterHeight - upDragTargetHeight);
        const double ratio = std::clamp(std::abs(rubberBanded.y) / denom, 0.0, 1.0);
        const double minScale = std::clamp(upDragTargetHeight / restingPlatterHeight, 0.35, 1.0);
        return std::clamp(std::lerp(1.0, minScale, ratio), 0.35, 1.0);
    }
    const double ratio = std::clamp(rubberBanded.y / downDragDismissDistance, 0.0, 1.0);
    return std::clamp(std::lerp(1.0, 0.7, ratio), 0.7, 1.0);
}

bool ContextMenuPanController::shouldDismissForRelease(
    ipr::Point rawTranslation, ipr::Point velocity, bool canSwipeDown
) {
    if (!canSwipeDown) {
        return false;
    }
    if (velocity.y >= fastDismissVelocity) {
        return true;
    }
    if (velocity.y > swipeDismissVelocity) {
        return true;
    }
    return std::abs(velocity.y) <= swipeDismissVelocity && rawTranslation.y > downDragDismissDistance;
}

bool ContextMenuPanController::shouldRecognizeSimultaneously(
    const GestureRecognizer &recognizer, const GestureRecognizer &other
) {
    if (&recognizer != pan_.get()) {
        return false;
    }
    if (dynamic_cast<const ActionScrubbingHandoffGestureRecognizer *>(&other) ||
        dynamic_cast<const ContinuousSelectionGestureRecognizer *>(&other)) {
        return true;
    }
    return false;
}

void ContextMenuPanController::handlePan() {
    if (!pan_ || !delegate_) {
        return;
    }
    const auto container = containerView_.lock();
    if (!container) {
        return;
    }
    const auto state = pan_->state();
    const auto raw = pan_->translationInView(container).value_or(ipr::Point{});
    const auto velocity = pan_->velocityInView(container).value_or(ipr::Point{});

    if (state == GestureState::Began || state == GestureState::Changed) {
        dragging_ = true;
        const bool canSwipeDown = canSwipeDownToDismiss();
        const auto rubberBanded = rubberBandedTranslation(raw, canSwipeDown);
        offsetX_.target = rubberBanded.x;
        offsetY_.target = rubberBanded.y;
        scaleMultiplier_.target = platterScaleMultiplierForTranslation(
            rubberBanded, delegate_->panControllerRestingPlatterHeight()
        );
        menuCollapse_.target = (canSwipeDown && rubberBanded.y > swipeDownTearOffThreshold) ? 1.0 : 0.0;
        delegate_->panControllerDidUpdate();
        return;
    }

    if (state == GestureState::Ended || state == GestureState::Cancelled) {
        const bool canSwipeDown = canSwipeDownToDismiss();
        waitingForInitialTouchEnd_ = false;
        dragging_ = false;
        if (state == GestureState::Ended && shouldDismissForRelease(raw, velocity, canSwipeDown)) {
            const double handoffVelocity = std::clamp(velocity.y, 0.0, maxDismissHandoffVelocity);
            delegate_->panControllerDidRequestDismiss(handoffVelocity);
            return;
        }
        returnToDetent();
        delegate_->panControllerDidUpdate();
    }
}

void ContextMenuPanController::returnToDetent() {
    offsetX_.target = 0;
    offsetY_.target = 0;
    scaleMultiplier_.target = 1.0;
    menuCollapse_.target = 0.0;
}

void ContextMenuPanController::prepareForDismissal() {
    setEnabled(false);
    dragging_ = false;
    dismissing_ = true;
    offsetX_.target = 0;
    offsetY_.target = 0;
    scaleMultiplier_.target = 1.0;
    if (menuCollapse_.value > 0.05) {
        menuCollapse_.target = 1.0;
    }
}

bool ContextMenuPanController::advance(double delta) {
    const auto &spring =
        dismissing_ ? panDismissalSpring : (dragging_ ? panTrackingSpring : panDetentReturnSpring);
    bool pending = false;
    pending |= offsetX_.advance(spring, delta, 0.5);
    pending |= offsetY_.advance(spring, delta, 0.5);
    pending |= scaleMultiplier_.advance(spring, delta, 0.001);
    pending |= menuCollapse_.advance(spring, delta, 0.005);
    return pending;
}

} // namespace uiui::detail::contextMenu
