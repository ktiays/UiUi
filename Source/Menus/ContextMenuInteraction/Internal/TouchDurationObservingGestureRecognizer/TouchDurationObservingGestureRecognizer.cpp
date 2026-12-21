//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenuInteraction/Internal/TouchDurationObservingGestureRecognizer/TouchDurationObservingGestureRecognizer.h"
#include "UiUi/Views/View/View.h"
#include "UiUi/Application/Window.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::contextMenu {
TouchDurationObservingGestureRecognizer::TouchDurationObservingGestureRecognizer(bool pointer)
    : pointer_(pointer) {
    setCancelsTouchesInView(false);
    setShouldReceive([pointer](const PointerEvent &sample) {
        if (!pointer) {
            return sample.kind == PointerKind::Touch;
        }
        return sample.kind == PointerKind::IndirectPointer &&
               sample.buttons == static_cast<uint32_t>(EventButtonMask::Primary) &&
               !(sample.modifiers & static_cast<uint32_t>(KeyModifierFlags::Control));
    });
}

void TouchDurationObservingGestureRecognizer::reset() {
    start_.reset();
    force_ = 0;
    elapsed_ = 0;
    multiplier_ = 1;
    clickedDown_ = false;
}

std::optional<ipr::Point>
TouchDurationObservingGestureRecognizer::locationInView(const std::shared_ptr<View> &target) const {
    const auto owner = view();
    const auto window = owner ? owner->window() : nullptr;
    return target && window ? window->convertPointToView(location_, target) : std::optional(location_);
}

double TouchDurationObservingGestureRecognizer::clickDownDuration() const {
    const auto owner = view();
    return owner && owner->traitCollection().userInterfaceIdiom == UserInterfaceIdiom::Pad ? 0.325 : 0.4;
}

bool TouchDurationObservingGestureRecognizer::readyToPresent() const {
    return clickedDown_ && (state() == GestureState::Ended || elapsed_ > 0.725 / multiplier_);
}

double TouchDurationObservingGestureRecognizer::highlightProgress() const {
    if (!start_ || !isRecognizing()) {
        return 0;
    }
    const double adjustedDuration = clickDownDuration() / multiplier_;
    const double clickDownProgress = elapsed_ / adjustedDuration;
    const double minRatio = 0.15 / adjustedDuration;
    const double base =
        minRatio < 1.0 ? std::clamp((clickDownProgress - minRatio) / (1.0 - minRatio), 0.0, 1.0) : 1.0;
    const double overflow = std::max(0.0, clickDownProgress - 1.0);
    return base + overflow;
}

void TouchDurationObservingGestureRecognizer::pointerEvent(const PointerEvent &event) {
    location_ = event.location;
    force_ = event.pressure;
    if (event.phase == PointerPhase::Began && !start_) {
        start_ = event.timestamp;
        origin_ = location_;
        return;
    }
    const double slop = pointer_ ? 3 : (isRecognizing() ? 20 : 10);
    if (event.phase == PointerPhase::Cancelled || event.phase == PointerPhase::Began ||
        std::abs(location_.x - origin_.x) > slop || std::abs(location_.y - origin_.y) > slop) {
        setState(isRecognizing() ? GestureState::Cancelled : GestureState::Failed);
    } else if (event.phase == PointerPhase::Ended) {
        setState(isRecognizing() ? GestureState::Ended : GestureState::Failed);
    }
}

void TouchDurationObservingGestureRecognizer::advanceTime(double timestamp) {
    if (!start_) {
        return;
    }
    elapsed_ = timestamp - *start_;
    if (state() == GestureState::Possible) {
        if (elapsed_ >= 0.15 || force_ >= 2.6) {
            setState(GestureState::Began);
        }
    } else if (isRecognizing()) {
        const double threshold = pointer_ ? 1.5 : 0.55;
        const double acceleration = pointer_ ? 0.2 : 0.55;
        multiplier_ = std::max(multiplier_, 1 + (force_ - threshold) * acceleration);
        const double duration = clickDownDuration();
        clickedDown_ = clickedDown_ || elapsed_ >= duration / multiplier_ ||
                       (!pointer_ && force_ >= 4 && elapsed_ >= 0.05);
        setState(GestureState::Changed);
    }
}
} // namespace uiui::detail::contextMenu
