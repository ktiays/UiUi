//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/ActionScrubbingHandoffGestureRecognizer/ActionScrubbingHandoffGestureRecognizer.h"
#include <cmath>
#include <stdexcept>

namespace uiui::detail::contextMenu {
ActionScrubbingHandoffGestureRecognizer::ActionScrubbingHandoffGestureRecognizer() {
    setCancelsTouchesInView(false);
}

void ActionScrubbingHandoffGestureRecognizer::setHysteresis(double hysteresis) {
    if (!std::isfinite(hysteresis) || hysteresis < 0) {
        throw std::invalid_argument("The handoff hysteresis must be finite and nonnegative");
    }
    hysteresis_ = hysteresis;
}

void ActionScrubbingHandoffGestureRecognizer::touchesBegan(const Touches &, const Event &) {
    initialLocation_ = locationInView(nullptr).value_or(ipr::Point{});
    beginGestureIfPossible();
}

void ActionScrubbingHandoffGestureRecognizer::touchesMoved(const Touches &, const Event &) {
    const auto current = state();
    if (current == GestureState::Possible) {
        beginGestureIfPossible();
    } else if (current == GestureState::Began || current == GestureState::Changed) {
        setState(gestureIsStillValid() ? GestureState::Changed : GestureState::Cancelled);
    }
}

void ActionScrubbingHandoffGestureRecognizer::touchesEnded(const Touches &, const Event &) {
    setState(GestureState::Ended);
}

void ActionScrubbingHandoffGestureRecognizer::touchesCancelled(const Touches &, const Event &) {
    setState(GestureState::Cancelled);
}

void ActionScrubbingHandoffGestureRecognizer::beginGestureIfPossible() {
    if (state() != GestureState::Possible) {
        return;
    }
    if (!gestureIsStillValid()) {
        setState(GestureState::Failed);
    } else if (satisfiedHysteresis()) {
        setState(GestureState::Began);
    }
}

bool ActionScrubbingHandoffGestureRecognizer::gestureIsStillValid() const {
    const auto event = activeTouchesEvent();
    return !event || event->allTouches().size() < 2;
}

bool ActionScrubbingHandoffGestureRecognizer::satisfiedHysteresis() const {
    const auto location = locationInView(nullptr).value_or(ipr::Point{});
    const double distance =
        std::abs(std::hypot(location.x - initialLocation_.x, location.y - initialLocation_.y));
    return distance >= hysteresis_;
}
} // namespace uiui::detail::contextMenu
