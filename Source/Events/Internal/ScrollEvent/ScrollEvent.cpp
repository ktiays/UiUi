//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Events/Internal/ScrollEvent/ScrollEvent.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail {
namespace {
// DiscreteScrollMinimumDelta.
constexpr double discreteScrollMinimumDelta = 3;

bool terminal(ScrollPhase phase) {
    return phase == ScrollPhase::Ended || phase == ScrollPhase::Cancelled;
}
} // namespace

ScrollEvent::ScrollEvent(uint64_t identifier) : identifier_(identifier) {
    type_ = EventType::Scroll;
}

void ScrollEvent::setHIDEvent(
    const ScrollFrame &frame, const std::shared_ptr<View> &window, double deliveryTimestamp
) {
    frame_ = frame;
    window_ = window;
    sceneReferenceLocation_ = frame.location;
    timestamp_ = frame.timestamp;
    deliveryTimestamp_ = deliveryTimestamp;
    buttonMask_ = EventButtonMask::None;
    modifierFlags_ = static_cast<KeyModifierFlags>(frame.modifiers);
    switch (frame.phase) {
        case InputPhase::Began:
            phase_ = ScrollPhase::Began;
            if (lastReceivedPhase_ == ScrollPhase::Changed && scrollType() == ScrollType::Discrete) {
                phase_ = ScrollPhase::Changed;
            }
            break;
        case InputPhase::Changed:
            phase_ = ScrollPhase::Changed;
            break;
        case InputPhase::Ended:
            phase_ = ScrollPhase::Ended;
            break;
        case InputPhase::Cancelled:
            phase_ = ScrollPhase::Cancelled;
            break;
        case InputPhase::MayBegin:
            phase_ = ScrollPhase::MayBegin;
            break;
        case InputPhase::None:
            phase_ = ScrollPhase::None;
            break;
    }
}

void ScrollEvent::clearHIDEvent() {
    lastReceivedPhase_ = phase_;
    phase_ = ScrollPhase::None;
    lastDeliveredPhase_ = ScrollPhase::None;
    frame_.reset();
}

bool ScrollEvent::shouldSendEvent() const {
    return !terminal(phase_) || phase_ != lastReceivedPhase_;
}

ScrollType ScrollEvent::scrollType() const {
    if (frame_ && frame_->source == ScrollSource::Mouse && !frame_->hasDigitizerSurface) {
        return ScrollType::Discrete;
    }
    return ScrollType::Continuous;
}

bool ScrollEvent::isHighResolution() const {
    return frame_ && frame_->highResolution;
}

ScrollDeviceCategory ScrollEvent::scrollDeviceCategory() const {
    if (!frame_) {
        return ScrollDeviceCategory::Unknown;
    }
    if (frame_->source == ScrollSource::Trackpad) {
        return ScrollDeviceCategory::Trackpad;
    }
    if (frame_->source == ScrollSource::Mouse) {
        if (scrollType() == ScrollType::Continuous) {
            return ScrollDeviceCategory::ContinuousMouse;
        }
        return isHighResolution() ? ScrollDeviceCategory::HighResolutionDiscreteMouse
                                  : ScrollDeviceCategory::LowResolutionDiscreteMouse;
    }
    return ScrollDeviceCategory::Unknown;
}

std::optional<ipr::Point> ScrollEvent::locationInView(const std::shared_ptr<View> &view) const {
    const auto window = window_.lock();
    if (!view || view == window) {
        return sceneReferenceLocation_;
    }
    if (!window) {
        return std::nullopt;
    }
    return window->convertPointToView(sceneReferenceLocation_, view);
}

ipr::Point ScrollEvent::acceleratedDelta() const {
    return frame_ ? frame_->delta : ipr::Point{};
}

ipr::Point ScrollEvent::nonAcceleratedDelta() const {
    return frame_ ? frame_->nonAcceleratedDelta.value_or(frame_->delta) : ipr::Point{};
}

ipr::Point
ScrollEvent::adjustedDeltaForPan(bool withAcceleration, bool honoringScrollDirectionPreference) const {
    auto delta = withAcceleration ? acceleratedDelta() : nonAcceleratedDelta();
    if (scrollType() == ScrollType::Discrete) {
        const auto minimum = [](double value) {
            return value != 0 && std::abs(value) < discreteScrollMinimumDelta
                       ? std::copysign(discreteScrollMinimumDelta, value)
                       : value;
        };
        delta = {minimum(delta.x), minimum(delta.y)};
    }
    if (!honoringScrollDirectionPreference && !directionInvertedFromDevice()) {
        delta = {-delta.x, -delta.y};
    }
    if ((modifierFlags() & KeyModifierFlags::Shift) != KeyModifierFlags::None &&
        scrollType() == ScrollType::Discrete && !isHighResolution()) {
        delta = {-delta.y, -delta.x};
    }
    return delta;
}

bool ScrollEvent::directionInvertedFromDevice() const {
    return frame_ && frame_->directionInvertedFromDevice;
}

std::vector<std::shared_ptr<GestureRecognizer>> ScrollEvent::keptGestureRecognizers() const {
    std::vector<std::shared_ptr<GestureRecognizer>> recognizers;
    if (gestureRecognizers_) {
        for (const auto &weak : *gestureRecognizers_) {
            if (auto recognizer = weak.lock()) {
                recognizers.push_back(std::move(recognizer));
            }
        }
    }
    return recognizers;
}

std::vector<std::shared_ptr<GestureRecognizer>> ScrollEvent::gestureRecognizersForWindow(const View *) const {
    std::vector<std::shared_ptr<GestureRecognizer>> recognizers;
    if (gestureRecognizers_) {
        return keptGestureRecognizers();
    }
    if (phase_ != ScrollPhase::MayBegin && phase_ != ScrollPhase::Began) {
        return {};
    }
    if (hitTest_) {
        if (const auto window = window_.lock()) {
            recognizers = hitTest_(const_cast<ScrollEvent &>(*this), window, sceneReferenceLocation_);
        }
    }
    gestureRecognizers_.emplace(recognizers.begin(), recognizers.end());
    return recognizers;
}

bool ScrollEvent::sendEventToGestureRecognizer(GestureRecognizer &recognizer) {
    const auto lifetime = shared_from_this();
    recognizer.componentsChanged({}, *this);
    return true;
}

void ScrollEvent::wasDeliveredToGestureRecognizers() {
    lastDeliveredPhase_ = phase_;
}

bool ScrollEvent::hasDeliveredTerminalPhase() const {
    return terminal(lastDeliveredPhase_);
}

void ScrollEvent::removeGestureRecognizer(const GestureRecognizer &recognizer) {
    if (gestureRecognizers_) {
        std::erase_if(*gestureRecognizers_, [&](const auto &weak) {
            const auto strong = weak.lock();
            return !strong || strong.get() == &recognizer;
        });
    }
}

void ScrollEvent::removeGestureRecognizersFromWindows() {
    const auto lifetime = shared_from_this();
    if (!hasDeliveredTerminalPhase()) {
        removeGestureRecognizersSendingCancelledEvent(keptGestureRecognizers());
    }
    gestureRecognizers_.reset();
}

void ScrollEvent::removeGestureRecognizersSendingCancelledEvent(
    const std::vector<std::shared_ptr<GestureRecognizer>> &recognizers
) {
    const auto lifetime = shared_from_this();
    for (const auto &recognizer : recognizers) {
        if (recognizer->delivered_) {
            const auto deliver = [&] {
                const auto phase = std::exchange(phase_, ScrollPhase::Cancelled);
                sendEventToGestureRecognizer(*recognizer);
                phase_ = phase;
            };
            if (deliveryHandler_) {
                deliveryHandler_(*recognizer, deliver);
            } else {
                deliver();
            }
        }
        removeGestureRecognizer(*recognizer);
    }
}

} // namespace uiui::detail
