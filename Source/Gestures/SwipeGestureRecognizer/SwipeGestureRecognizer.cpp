//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/SwipeGestureRecognizer/SwipeGestureRecognizer.h"
#include <cmath>
#include <algorithm>
#include <stdexcept>
#include "UiUi/Views/View/View.h"

namespace uiui {

void SwipeGestureRecognizer::setDirection(SwipeDirection direction) {
    if ((static_cast<unsigned>(direction) & ~15u) || static_cast<unsigned>(direction) == 0) {
        throw std::invalid_argument("Invalid swipe directions");
    }
    direction_ = direction;
}

void SwipeGestureRecognizer::setNumberOfTouchesRequired(unsigned count) {
    if (!count) {
        throw std::invalid_argument("Touch count must be positive");
    }
    touchesRequired_ = count;
}

void SwipeGestureRecognizer::reset() {
    points_.clear();
    origins_.clear();
    started_ = 0;
    pendingFailure_ = false;
}

std::optional<ipr::Point> SwipeGestureRecognizer::locationInView(const std::shared_ptr<View> &target) const {
    auto root = view();
    if (!root) {
        return std::nullopt;
    }
    while (root->superview()) {
        root = root->superview();
    }
    ipr::Point start;
    for (const auto &[identifier, origin] : origins_) {
        start.x += origin.x / origins_.size();
        start.y += origin.y / origins_.size();
    }
    return target ? root->convertPointToView(start, target) : std::optional(start);
}

void SwipeGestureRecognizer::touchesMoved(const Touches &touches, const Event &) {
    std::optional<PointerEvent> last;
    for (const auto &touch : touches) {
        const auto sample = touch->pointerEvent();
        if (!points_.contains(sample.identifier)) {
            continue;
        }
        if (last) {
            points_[last->identifier] = last->location;
        }
        last = sample;
    }
    if (last) {
        pointerEvent(*last);
    }
}

void SwipeGestureRecognizer::pointerEvent(const PointerEvent &event) {
    if (event.phase == PointerPhase::Began) {
        if (pendingFailure_ || points_.size() >= touchesRequired_) {
            pendingFailure_ = true;
            return;
        }
        points_[event.identifier] = origins_[event.identifier] = event.location;
        started_ = event.timestamp;
        return;
    }
    if (!points_.contains(event.identifier)) {
        return;
    }
    if (event.phase == PointerPhase::Ended || event.phase == PointerPhase::Cancelled) {
        points_.erase(event.identifier);
        pendingFailure_ = true;
        if (points_.empty()) {
            setState(GestureState::Failed);
        }
        return;
    }
    points_[event.identifier] = event.location;
    const double elapsed = event.timestamp - started_;
    if (elapsed > .5) {
        setState(GestureState::Failed);
        return;
    }
    if (pendingFailure_) {
        return;
    }
    const double minimum = 50 * (1 - std::clamp(elapsed, 0.0, .5) * .94);
    const double maximumSecondary = 50 * (1 - std::clamp(elapsed, 0.0, .5) * .98);
    bool allMatched = points_.size() == touchesRequired_;
    const unsigned directions = static_cast<unsigned>(direction_);
    for (const auto &[id, point] : points_) {
        const double x = point.x - origins_[id].x, y = point.y - origins_[id].y;
        bool matched = false, possible = false;
        for (unsigned bit : {1u, 2u, 4u, 8u}) {
            if (!(directions & bit)) {
                continue;
            }
            const double primary = bit == 1 ? x : bit == 2 ? -x : bit == 4 ? -y : y;
            const double secondary = bit <= 2 ? std::abs(y) : std::abs(x);
            possible |= primary >= 0 && secondary <= maximumSecondary;
            matched |= primary >= minimum && secondary <= maximumSecondary;
        }
        if (!possible) {
            setState(GestureState::Failed);
            return;
        }
        allMatched &= matched;
    }
    if (allMatched) {
        setState(GestureState::Ended);
    }
}
} // namespace uiui
