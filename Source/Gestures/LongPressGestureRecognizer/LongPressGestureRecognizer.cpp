//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "Source/Gestures/Internal/ContactGeometry.h"
#include "Source/Gestures/Internal/TapRecognizerButtonMask.h"
#include <stdexcept>
#include "UiUi/Views/View/View.h"

namespace uiui {
LongPressGestureRecognizer::LongPressGestureRecognizer(double duration) {
    setMinimumPressDuration(duration);
}

void LongPressGestureRecognizer::setNumberOfTapsRequired(unsigned count) {
    tapsRequired_ = count;
}

void LongPressGestureRecognizer::setNumberOfTouchesRequired(unsigned count) {
    if (!count) {
        throw std::invalid_argument("Touch count must be positive");
    }
    touchesRequired_ = count;
}

void LongPressGestureRecognizer::setMinimumPressDuration(double duration) {
    if (!std::isfinite(duration) || duration < 0) {
        throw std::invalid_argument("Press duration must be finite and nonnegative");
    }
    minimumDuration_ = duration;
}

void LongPressGestureRecognizer::setAllowableMovement(double movement) {
    if (!std::isfinite(movement) || movement < 0) {
        throw std::invalid_argument("Movement must be finite and nonnegative");
    }
    allowableMovement_ = movement;
}

void LongPressGestureRecognizer::setButtonMaskRequired(EventButtonMask mask) {
    if (mask == EventButtonMask::None) {
        throw std::invalid_argument("buttonMaskRequired must be greater than 0");
    }
    buttonMaskRequired_ = mask;
}

bool LongPressGestureRecognizer::acceptsPointer(const PointerEvent &event) const {
    return GestureRecognizer::acceptsPointer(event) ||
           (event.kind == PointerKind::IndirectPointer &&
            (event.buttons & static_cast<uint32_t>(buttonMaskRequired_)) != 0);
}

void LongPressGestureRecognizer::touchesBegan(const Touches &touches, const Event &event) {
    if (!detail::tapRecognizerTouchesBeganMeetButtonMask(
            touches, event, buttonMaskRequired_, hasPointerTouch_
        )) {
        setState(GestureState::Failed);
        return;
    }
    GestureRecognizer::touchesBegan(touches, event);
}

void LongPressGestureRecognizer::reset() {
    hasPointerTouch_ = false;
    points_.clear();
    centroid_ = {};
    taps_ = 0;
    deadline_ = chordDeadline_ = 0;
    enoughTouches_ = false;
}

void LongPressGestureRecognizer::advanceTime(double timestamp) {
    if (chordDeadline_ > 0 && timestamp >= chordDeadline_) {
        setState(GestureState::Failed);
        return;
    }
    if (deadline_ > 0 && timestamp >= deadline_ && !isRecognizing()) {
        if (enoughTouches_ && !points_.empty() && taps_ == tapsRequired_) {
            deadline_ = 0;
            setState(GestureState::Began);
        } else {
            setState(GestureState::Failed);
        }
    }
}

std::optional<ipr::Point>
LongPressGestureRecognizer::locationInView(const std::shared_ptr<View> &target) const {
    auto root = view();
    if (!root) {
        return std::nullopt;
    }
    while (root->superview()) {
        root = root->superview();
    }
    const auto location = points_.empty() ? centroid_ : detail::contactCentroid(points_);
    return target ? root->convertPointToView(location, target) : std::optional(location);
}

void LongPressGestureRecognizer::touchesMoved(const Touches &touches, const Event &) {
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

void LongPressGestureRecognizer::pointerEvent(const PointerEvent &event) {
    if (event.phase == PointerPhase::Cancelled) {
        setState(isRecognizing() ? GestureState::Cancelled : GestureState::Failed);
        return;
    }
    if (event.phase == PointerPhase::Began) {
        if (points_.size() >= touchesRequired_) {
            if (!isRecognizing()) {
                setState(GestureState::Failed);
            }
            return;
        }
        if (points_.empty()) {
            chordDeadline_ = event.timestamp + .75;
            enoughTouches_ = false;
            deadline_ = 0;
        }
        points_[event.identifier] = event.location;
        centroid_ = detail::contactCentroid(points_);
        if (points_.size() == touchesRequired_) {
            origin_ = detail::contactCentroid(points_);
            enoughTouches_ = true;
            chordDeadline_ = 0;
            deadline_ = event.timestamp + (taps_ == tapsRequired_ ? minimumDuration_ : 1.5);
            if (taps_ == tapsRequired_ && minimumDuration_ == 0) {
                deadline_ = 0;
                setState(GestureState::Began);
            }
        }
        return;
    }
    if (!points_.contains(event.identifier)) {
        return;
    }
    if (event.phase == PointerPhase::Ended) {
        points_[event.identifier] = event.location;
        centroid_ = detail::contactCentroid(points_);
        points_.erase(event.identifier);
        if (isRecognizing()) {
            setState(GestureState::Ended);
        } else if (taps_ < tapsRequired_ && enoughTouches_) {
            if (points_.empty()) {
                ++taps_;
                enoughTouches_ = false;
                deadline_ = event.timestamp + .35;
            }
        } else {
            setState(GestureState::Failed);
        }
        return;
    }
    points_[event.identifier] = event.location;
    centroid_ = detail::contactCentroid(points_);
    if (isRecognizing()) {
        setState(GestureState::Changed);
    } else if (enoughTouches_ &&
               detail::contactDistance(detail::contactCentroid(points_), origin_) > allowableMovement_) {
        setState(GestureState::Failed);
    }
}
} // namespace uiui
