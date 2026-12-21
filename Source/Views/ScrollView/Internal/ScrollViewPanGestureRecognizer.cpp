//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/ScrollView/Internal/ScrollViewPanGestureRecognizer.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include <cmath>
#include <numbers>

namespace uiui::detail {
namespace {

// tan(60 degrees): the off-axis limit of a single-axis drag.
constexpr double offAxisRatio = std::numbers::sqrt3;
// 20 and 70 degrees, the directional lock sectors.
constexpr double horizontalLockAngle = 20.0 * std::numbers::pi / 180.0;
constexpr double verticalLockAngle = 70.0 * std::numbers::pi / 180.0;
// Once dragging, the lock is reconsidered only after a pause this long.
constexpr double lockReconsiderationPause = 0.6;

} // namespace

ScrollViewPanGestureRecognizer::ScrollViewPanGestureRecognizer() {
    setAllowedScrollTypesMask(ScrollTypeMask::All);
}

double ScrollViewPanGestureRecognizer::eventTimestamp() const {
    return eventTimestamp_;
}

ipr::Point ScrollViewPanGestureRecognizer::velocity() const {
    return caught_ || activeEventIsDiscrete_ ? ipr::Point{} : PanGestureRecognizer::velocity();
}

std::optional<ipr::Point>
ScrollViewPanGestureRecognizer::velocityInView(const std::shared_ptr<View> &target) const {
    if (caught_ || activeEventIsDiscrete_) {
        return view() ? std::optional<ipr::Point>(ipr::Point{}) : std::nullopt;
    }
    return PanGestureRecognizer::velocityInView(target);
}

std::optional<ipr::Point> ScrollViewPanGestureRecognizer::velocityIncludingDiscreteScrollInView(
    const std::shared_ptr<View> &target
) const {
    if (caught_) {
        return view() ? std::optional<ipr::Point>(ipr::Point{}) : std::nullopt;
    }
    return vectorInView(PanGestureRecognizer::velocity(), target);
}

std::optional<ipr::Point>
ScrollViewPanGestureRecognizer::translationInView(const std::shared_ptr<View> &target) const {
    auto translation = PanGestureRecognizer::translationInView(target);
    if (translation) {
        translation->x *= discreteFastScrollMultiplier_;
        translation->y *= discreteFastScrollMultiplier_;
    }
    return translation;
}

std::shared_ptr<const detail::ScrollEvent> ScrollViewPanGestureRecognizer::activeScrollEvent() const {
    return std::static_pointer_cast<const detail::ScrollEvent>(activeEventOfType(EventType::Scroll));
}

bool ScrollViewPanGestureRecognizer::firstActiveTouchIsPointerTouch() const {
    const auto touches = activeTouches();
    return !touches.empty() && touches.front()->isPointerTouch();
}

bool ScrollViewPanGestureRecognizer::shouldReceiveEvent(const Event &event) const {
    if (event.type() != EventType::Scroll) {
        return PanGestureRecognizer::shouldReceiveEvent(event);
    }
    const auto owner = std::dynamic_pointer_cast<ScrollView>(view());
    const bool receives = PanGestureRecognizer::shouldReceiveEvent(event);
    if (receives && owner && !owner->isTracking()) {
        const auto &scroll = static_cast<const detail::ScrollEvent &>(event);
        owner->beginTrackingWithEvent(scroll.timestamp(), scroll.scrollDeviceCategory());
    }
    return receives;
}

bool ScrollViewPanGestureRecognizer::shouldReceiveTouch(const Touch &touch, const Event &) const {
    const auto owner = std::dynamic_pointer_cast<ScrollView>(view());
    if (!owner) {
        return true;
    }
    if (numberOfTrackedTouches() == 0) {
        scrollViewCanScrubWithTouch_ = owner->canScrubWithTouch(touch);
    }
    if (touch.isPointerTouch() && !scrollViewCanScrubWithTouch_ && !owner->supportsPointerDragScrolling()) {
        if (owner->isDecelerating() && !owner->isBouncing()) {
            owner->stopScrollingNotify(true, false);
        }
        return false;
    }
    return true;
}

double ScrollViewPanGestureRecognizer::movementThreshold() const {
    if (numberOfTrackedTouches() == 1 && scrollViewCanScrubWithTouch_) {
        return 0;
    }
    return PanGestureRecognizer::movementThreshold();
}

void ScrollViewPanGestureRecognizer::beginScrollWithEvent() {
    const auto owner = std::dynamic_pointer_cast<ScrollView>(view());
    if (owner && owner->catchesScrollingAtTouchDown()) {
        caught_ = true;
        setState(GestureState::Began);
        lockingAxis_ = lastLockingAxis_;
    }
    lastLockingAxis_ = Axis::Neither;
}

void ScrollViewPanGestureRecognizer::handleCaughtDeceleratingScrollViewWithEvent() {
    if (!caught_) {
        return;
    }
    if (shouldTryToBegin(movement())) {
        caught_ = false;
        const double h = movementThreshold();
        const auto m = movement();
        setTranslation(
            {m.x > 0 ? std::max(m.x - h, 0.0) : std::min(m.x + h, 0.0),
             m.y > 0 ? std::max(m.y - h, 0.0) : std::min(m.y + h, 0.0)}
        );
    } else {
        setTranslation({});
    }
}

void ScrollViewPanGestureRecognizer::scrollingChangedWithEvent(const detail::ScrollEvent &event) {
    eventTimestamp_ = event.timestamp();
    const auto phase = event.phase();
    const auto before = state();
    const auto end = [&] {
        const auto current = state();
        if (current == GestureState::Began || current == GestureState::Changed) {
            setState(GestureState::Ended);
        } else if (current == GestureState::Possible) {
            // scrollCancelled
            setState(GestureState::Failed);
        }
        activeEventIsDiscrete_ = false;
    };
    if (before == GestureState::Began && phase == ScrollPhase::Cancelled) {
        if (!isDelivered() && caught_) {
            setState(GestureState::Ended);
        }
        PanGestureRecognizer::scrollingChangedWithEvent(event);
        end();
        return;
    }
    PanGestureRecognizer::scrollingChangedWithEvent(event);
    if (phase == ScrollPhase::MayBegin || phase == ScrollPhase::Began) {
        if (before == GestureState::Possible) {
            activeEventIsDiscrete_ = event.scrollType() == ScrollType::Discrete;
            beginScrollWithEvent();
        }
    } else if (phase == ScrollPhase::Ended || phase == ScrollPhase::Cancelled) {
        end();
    } else if (phase == ScrollPhase::Changed) {
        setShouldTryToBeginEventType(EventType::Scroll);
        handleCaughtDeceleratingScrollViewWithEvent();
        setShouldTryToBeginEventType(EventType::Touches);
    }
}

void ScrollViewPanGestureRecognizer::pointerEvent(const PointerEvent &event) {
    eventTimestamp_ = event.timestamp;
    const auto owner = std::dynamic_pointer_cast<ScrollView>(view());
    const bool firstContact = event.phase == PointerPhase::Began && numberOfTrackedTouches() == 0;
    if (owner && firstContact) {
        owner->beginTrackingWithEvent(event.timestamp, ScrollDeviceCategory::Unknown);
    }
    PanGestureRecognizer::pointerEvent(event);
    if (owner && firstContact && !isRecognizing()) {
        // The first touch begins scrolling; the drag of a moving view begins with it.
        beginScrollWithEvent();
    } else if (caught_ && event.phase == PointerPhase::Moved) {
        handleCaughtDeceleratingScrollViewWithEvent();
    }
    if (owner && (event.phase == PointerPhase::Ended || event.phase == PointerPhase::Cancelled) &&
        numberOfTrackedTouches() == 0) {
        if (event.phase == PointerPhase::Cancelled) {
            owner->cancelTouchTracking();
        }
        owner->pointerTrackingEnded();
    }
}

void ScrollViewPanGestureRecognizer::reset() {
    PanGestureRecognizer::reset();
    caught_ = false;
    scrollViewCanScrubWithTouch_ = false;
    discreteFastScrollMultiplier_ = 1;
    lastLockingAxis_ = lockingAxis_;
    lockingAxis_ = Axis::Neither;
    lastSampleTimestamp_.reset();
    if (auto owner = std::dynamic_pointer_cast<ScrollView>(view())) {
        owner->pointerTrackingEnded();
    }
}

bool ScrollViewPanGestureRecognizer::shouldTryToBegin(ipr::Point movement) {
    if (!PanGestureRecognizer::shouldTryToBegin(movement)) {
        return false;
    }
    const auto owner = std::dynamic_pointer_cast<ScrollView>(view());
    if (!owner) {
        return false;
    }
    const bool canX = owner->canScrollHorizontally();
    const bool canY = owner->canScrollVertically();
    const double h = movementThreshold();
    const bool willX = std::abs(movement.x) >= h;
    const bool willY = std::abs(movement.y) >= h;
    if ((!canX && !canY) || (!canX && !willY) || (!canY && !willX)) {
        return false;
    }
    // The off-axis restart applies to touches events only.
    if (shouldTryToBeginEventType() == EventType::Touches && canX != canY && willX && willY) {
        const double along = canY ? movement.y : movement.x;
        const double across = canY ? movement.x : movement.y;
        if (std::abs(across) > offAxisRatio * std::abs(along)) {
            restartMovement();
            return false;
        }
    }
    return true;
}

ipr::Point ScrollViewPanGestureRecognizer::adjustedMovement(ipr::Point movement, double timestamp) {
    const auto owner = std::dynamic_pointer_cast<ScrollView>(view());
    const auto previous = std::exchange(lastSampleTimestamp_, timestamp);
    if (!owner || !owner->isDirectionalLockEnabled()) {
        return movement;
    }
    const bool dragging = isRecognizing();
    const bool reconsiders = !dragging || !previous || timestamp - *previous >= lockReconsiderationPause;
    if (reconsiders && (movement.x != 0 || movement.y != 0)) {
        const bool canX = owner->canScrollHorizontally();
        const bool canY = owner->canScrollVertically();
        if (movement.y == 0) {
            if (canX) {
                lockingAxis_ = Axis::Horizontal;
            }
        } else if (movement.x == 0) {
            if (canY) {
                lockingAxis_ = Axis::Vertical;
            }
        } else {
            const double angle = std::atan(std::abs(movement.y / movement.x));
            if (angle <= horizontalLockAngle && canX) {
                lockingAxis_ = Axis::Horizontal;
            } else if (angle >= verticalLockAngle && canY) {
                lockingAxis_ = Axis::Vertical;
            }
        }
    }
    if (lockingAxis_ == Axis::Horizontal) {
        movement.y = 0;
    } else if (lockingAxis_ == Axis::Vertical) {
        movement.x = 0;
    }
    return movement;
}

} // namespace uiui::detail
