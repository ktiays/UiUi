//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/HoverGestureRecognizer/HoverGestureRecognizer.h"
#include "UiUi/Events/Internal/HoverEvent/HoverEvent.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>

namespace uiui {
std::optional<ipr::Point> HoverGestureRecognizer::locationInView(const std::shared_ptr<View> &view) const {
    if (!currentTouch_) {
        return ipr::Point{};
    }
    return currentTouch_->locationInView(view);
}

bool HoverGestureRecognizer::shouldReceiveTouch(const Touch &touch, const Event &) const {
    return !currentTouch_ || currentTouch_.get() == &touch;
}

// The phase test is UIKit's unsigned range check of phase − 3 against 5: Ended through RegionExited are
// not paused.
bool HoverGestureRecognizer::isPaused() const {
    if (currentTouch_) {
        const auto phase = currentTouch_->phase();
        if (phase == TouchPhase::Began || phase == TouchPhase::Moved || phase == TouchPhase::Stationary) {
            return pausesWhilePanning_;
        }
    }
    return GestureRecognizer::isPaused();
}

// UIKit asks the event's class (UIHoverEvent) before keeping it; UiUi's hover deliveries always carry the
// hover event. The HoverGesture logging is not reproduced.
void HoverGestureRecognizer::hoverEntered(const Touches &touches, const Event &event) {
    if (currentHoverEvent_ || touches.size() != 1 || event.type() != EventType::Hover) {
        return;
    }
    currentHoverEvent_ = static_cast<const detail::HoverEvent &>(event).shared_from_this();
    currentTouch_ = touches.front();
    // UiUi's hover event reports none.
    trackpadFingerDownCount_ = 0;
    setState(GestureState::Began);
}

void HoverGestureRecognizer::hoverMoved(const Touches &touches, const Event &event) {
    if (currentHoverEvent_.get() != &event ||
        std::find(touches.begin(), touches.end(), currentTouch_) == touches.end()) {
        return;
    }
    previousTrackpadFingerDownCount_ = trackpadFingerDownCount_;
    trackpadFingerDownCount_ = 0;
    setState(GestureState::Changed);
}

void HoverGestureRecognizer::hoverExited(const Touches &, const Event &event) {
    if (currentHoverEvent_.get() != &event) {
        return;
    }
    resetInternalState();
    setState(GestureState::Ended);
}

void HoverGestureRecognizer::hoverCancelled(const Touches &, const Event &event) {
    if (currentHoverEvent_.get() != &event) {
        return;
    }
    resetInternalState();
    setState(GestureState::Cancelled);
}

void HoverGestureRecognizer::resetInternalState() {
    currentHoverEvent_.reset();
    currentTouch_.reset();
    previousTrackpadFingerDownCount_ = trackpadFingerDownCount_;
    trackpadFingerDownCount_ = 0;
}

void HoverGestureRecognizer::reset() {
    GestureRecognizer::reset();
    currentHoverEvent_.reset();
    currentTouch_.reset();
    previousTrackpadFingerDownCount_ = 0;
    trackpadFingerDownCount_ = 0;
}
} // namespace uiui
