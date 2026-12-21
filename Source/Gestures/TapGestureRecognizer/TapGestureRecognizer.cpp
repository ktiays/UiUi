//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "Source/Gestures/Internal/ContactGeometry.h"
#include "Source/Gestures/Internal/TapRecognizerButtonMask.h"
#include <stdexcept>
#include "UiUi/Views/View/View.h"

namespace uiui {
TapGestureRecognizer::TapGestureRecognizer(unsigned tapsRequired) {
    setNumberOfTapsRequired(tapsRequired);
}

void TapGestureRecognizer::setNumberOfTapsRequired(unsigned count) {
    if (!count) {
        throw std::invalid_argument("Tap count must be positive");
    }
    tapsRequired_ = count;
}

void TapGestureRecognizer::setNumberOfTouchesRequired(unsigned count) {
    if (!count) {
        throw std::invalid_argument("Touch count must be positive");
    }
    touchesRequired_ = count;
}

std::optional<ipr::Point> TapGestureRecognizer::locationInView(const std::shared_ptr<View> &target) const {
    const auto owner = view();
    if (!owner) {
        return std::nullopt;
    }
    auto root = owner;
    while (root->superview()) {
        root = root->superview();
    }
    if (enoughTouches_) {
        return target ? root->convertPointToView(origin_, target) : std::optional(origin_);
    }
    const auto bounds = owner->bounds();
    return owner->convertPointToView(
        {bounds.origin.x + bounds.size.width / 2, bounds.origin.y + bounds.size.height / 2},
        target ? target : root
    );
}

void TapGestureRecognizer::setButtonMaskRequired(EventButtonMask mask) {
    if (mask == EventButtonMask::None) {
        throw std::invalid_argument("buttonMaskRequired must be greater than 0");
    }
    buttonMaskRequired_ = mask;
}

bool TapGestureRecognizer::acceptsPointer(const PointerEvent &event) const {
    return GestureRecognizer::acceptsPointer(event) ||
           (event.kind == PointerKind::IndirectPointer &&
            (event.buttons & static_cast<uint32_t>(buttonMaskRequired_)) != 0);
}

void TapGestureRecognizer::touchesBegan(const Touches &touches, const Event &event) {
    if (!detail::tapRecognizerTouchesBeganMeetButtonMask(
            touches, event, buttonMaskRequired_, hasPointerTouch_
        )) {
        setState(GestureState::Failed);
        return;
    }
    GestureRecognizer::touchesBegan(touches, event);
}

void TapGestureRecognizer::reset() {
    hasPointerTouch_ = false;
    taps_ = 0;
    points_.clear();
    deadline_ = chordDeadline_ = 0;
    enoughTouches_ = false;
}

void TapGestureRecognizer::advanceTime(double timestamp) {
    if ((deadline_ > 0 && timestamp >= deadline_) || (chordDeadline_ > 0 && timestamp >= chordDeadline_)) {
        setState(GestureState::Failed);
    }
}

void TapGestureRecognizer::touchesMoved(const Touches &touches, const Event &) {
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

void TapGestureRecognizer::pointerEvent(const PointerEvent &event) {
    if (event.phase == PointerPhase::Cancelled) {
        setState(GestureState::Failed);
        return;
    }
    if (event.phase == PointerPhase::Began) {
        if (points_.size() >= touchesRequired_) {
            setState(GestureState::Failed);
            return;
        }
        if (points_.empty()) {
            deadline_ = event.timestamp + 1.5;
            chordDeadline_ = event.timestamp + .75;
            enoughTouches_ = false;
        }
        points_[event.identifier] = event.location;
        if (points_.size() == touchesRequired_) {
            const auto center = detail::contactCentroid(points_);
            if (taps_ && detail::contactDistance(center, origin_) > 45) {
                setState(GestureState::Failed);
                return;
            }
            origin_ = center;
            enoughTouches_ = true;
            chordDeadline_ = 0;
        }
        return;
    }
    if (!points_.contains(event.identifier)) {
        return;
    }
    if (event.phase == PointerPhase::Moved) {
        points_[event.identifier] = event.location;
        if (enoughTouches_ && detail::contactDistance(detail::contactCentroid(points_), origin_) > 45) {
            setState(GestureState::Failed);
        }
    } else {
        points_.erase(event.identifier);
        if (!enoughTouches_) {
            setState(GestureState::Failed);
        } else if (points_.empty()) {
            if (++taps_ == tapsRequired_) {
                deadline_ = 0;
                setState(GestureState::Ended);
            } else {
                deadline_ = event.timestamp + .35;
            }
        }
    }
}
} // namespace uiui
