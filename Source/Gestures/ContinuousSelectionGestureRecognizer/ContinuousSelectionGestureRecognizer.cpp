//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/ContinuousSelectionGestureRecognizer/ContinuousSelectionGestureRecognizer.h"
#include "UiUi/Application/Window.h"
#include <cmath>
#include <stdexcept>

namespace uiui {
void ContinuousSelectionGestureRecognizer::setAllowableMovement(ipr::Point value) {
    if (!std::isfinite(value.x) || !std::isfinite(value.y) || value.x < 0 || value.y < 0) {
        throw std::invalid_argument("Movement limits must be finite and nonnegative");
    }
    allowableMovement_ = value;
}

bool ContinuousSelectionGestureRecognizer::acceptsPointer(const PointerEvent &event) const {
    return !identifier_ && GestureRecognizer::acceptsPointer(event);
}

std::optional<ipr::Point>
ContinuousSelectionGestureRecognizer::locationInView(const std::shared_ptr<View> &view) const {
    auto root = root_.lock();
    if (!root) {
        return std::nullopt;
    }
    return view ? root->convertPointToView(location_, view) : location_;
}

std::optional<ipr::Point>
ContinuousSelectionGestureRecognizer::translationInView(const std::shared_ptr<View> &view) const {
    auto root = root_.lock();
    if (!root) {
        return std::nullopt;
    }
    const auto origin = view ? root->convertPointToView(origin_, view) : std::optional(origin_);
    const auto location = locationInView(view);
    if (!origin || !location) {
        return std::nullopt;
    }
    return ipr::Point{location->x - origin->x, location->y - origin->y};
}

void ContinuousSelectionGestureRecognizer::touchesBegan(const Touches &touches, const Event &) {
    if (identifier_ || touches.empty()) {
        return;
    }
    auto root = touches.front()->view();
    while (root && root->superview()) {
        root = root->superview();
    }
    root_ = root;
    identifier_ = touches.front()->identifier();
    origin_ = location_ = touches.front()->pointerEvent().location;
    setState(GestureState::Began);
}

void ContinuousSelectionGestureRecognizer::touchesMoved(const Touches &touches, const Event &) {
    for (const auto &touch : touches) {
        if (identifier_ != touch->identifier()) {
            continue;
        }
        location_ = touch->pointerEvent().location;
        if ((allowableMovement_.x > 0 && std::abs(location_.x - origin_.x) > allowableMovement_.x) ||
            (allowableMovement_.y > 0 && std::abs(location_.y - origin_.y) > allowableMovement_.y)) {
            identifier_.reset();
            setState(isRecognizing() ? GestureState::Cancelled : GestureState::Failed);
        } else if (isRecognizing()) {
            setState(GestureState::Changed);
        }
    }
}

void ContinuousSelectionGestureRecognizer::touchesEnded(const Touches &touches, const Event &) {
    for (const auto &touch : touches) {
        if (identifier_ != touch->identifier()) {
            continue;
        }
        location_ = touch->pointerEvent().location;
        identifier_.reset();
        setState(isRecognizing() ? GestureState::Ended : GestureState::Failed);
    }
}

void ContinuousSelectionGestureRecognizer::touchesCancelled(const Touches &, const Event &) {
    identifier_.reset();
    setState(isRecognizing() ? GestureState::Cancelled : GestureState::Failed);
}

void ContinuousSelectionGestureRecognizer::reset() {
    root_.reset();
    identifier_.reset();
    origin_ = location_ = {};
}
} // namespace uiui
