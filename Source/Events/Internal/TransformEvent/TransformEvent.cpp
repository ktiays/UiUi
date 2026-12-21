//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Events/Internal/TransformEvent/TransformEvent.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail {
namespace {
TransformPhase transformPhaseForComponentEvent(InputPhase phase) {
    switch (phase) {
        case InputPhase::Began:
            return TransformPhase::Began;
        case InputPhase::Changed:
            return TransformPhase::Changed;
        case InputPhase::Ended:
            return TransformPhase::Ended;
        case InputPhase::Cancelled:
            return TransformPhase::Cancelled;
        case InputPhase::MayBegin:
        case InputPhase::None:
            return TransformPhase::None;
    }
    return TransformPhase::None;
}

bool settled(TransformPhase phase) {
    return phase == TransformPhase::None || phase == TransformPhase::Ended ||
           phase == TransformPhase::Cancelled;
}
} // namespace

TransformEvent::TransformEvent(uint64_t identifier) : identifier_(identifier) {
    type_ = EventType::Transform;
}

void TransformEvent::reset() {
    scale_ = 0;
    scaleDelta_ = 0;
    rotation_ = 0;
    rotationDelta_ = 0;
    translation_ = {};
    translationMagDelta_ = 0;
    scalePhase_ = TransformPhase::None;
    rotationPhase_ = TransformPhase::None;
    translationPhase_ = TransformPhase::None;
}

void TransformEvent::setHIDEvent(
    const TransformFrame &frame, const std::shared_ptr<View> &window, double deliveryTimestamp
) {
    const auto current = phase();
    if (current == TransformPhase::Ended || current == TransformPhase::Cancelled ||
        current == TransformPhase::None) {
        reset();
    }
    window_ = window;
    sceneReferenceLocation_ = frame.location;
    timestamp_ = frame.timestamp;
    deliveryTimestamp_ = deliveryTimestamp;
    buttonMask_ = EventButtonMask::None;
    modifierFlags_ = static_cast<KeyModifierFlags>(frame.modifiers);
    if (frame.scalePhase) {
        scaleDelta_ = frame.scaleDelta;
        scale_ += frame.scaleDelta;
        scalePhase_ = transformPhaseForComponentEvent(*frame.scalePhase);
    }
    if (frame.rotationPhase) {
        rotationDelta_ = frame.rotationDelta;
        rotation_ += frame.rotationDelta;
        rotationPhase_ = transformPhaseForComponentEvent(*frame.rotationPhase);
    }
    if (frame.translationPhase) {
        translationMagDelta_ = std::hypot(frame.translationDelta.x, frame.translationDelta.y);
        translation_ = {translation_.x + frame.translationDelta.x, translation_.y + frame.translationDelta.y};
        translationPhase_ = transformPhaseForComponentEvent(*frame.translationPhase);
    }
}

TransformPhase TransformEvent::phase() const {
    const auto a = scalePhase_;
    const auto b = rotationPhase_;
    const auto c = translationPhase_;
    if (a == TransformPhase::None && b == TransformPhase::None && c == TransformPhase::None) {
        return TransformPhase::None;
    }
    if (a == TransformPhase::Cancelled && b == TransformPhase::Cancelled && c == TransformPhase::Cancelled) {
        return TransformPhase::Cancelled;
    }
    if (settled(a) && settled(b) && settled(c)) {
        return TransformPhase::Ended;
    }
    if (a == TransformPhase::Changed || b == TransformPhase::Changed || c == TransformPhase::Changed) {
        return TransformPhase::Changed;
    }
    if (a == TransformPhase::Began || b == TransformPhase::Began || c == TransformPhase::Began) {
        return TransformPhase::Began;
    }
    return TransformPhase::None;
}

double TransformEvent::scale() const {
    double scale = scale_;
    if (scale < 0) {
        scale = 1 / (std::pow(-scale, 1.1) * 1.9 + 1) + -1;
    }
    return scale + 1;
}

std::optional<ipr::Point> TransformEvent::locationInView(const std::shared_ptr<View> &view) const {
    const auto window = window_.lock();
    if (!view || view == window) {
        return sceneReferenceLocation_;
    }
    if (!window) {
        return std::nullopt;
    }
    return window->convertPointToView(sceneReferenceLocation_, view);
}

std::vector<std::shared_ptr<GestureRecognizer>> TransformEvent::keptGestureRecognizers() const {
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

std::vector<std::shared_ptr<GestureRecognizer>>
TransformEvent::gestureRecognizersForWindow(const View *) const {
    if (gestureRecognizers_) {
        return keptGestureRecognizers();
    }
    if (phase() != TransformPhase::Began) {
        return {};
    }
    std::vector<std::shared_ptr<GestureRecognizer>> recognizers;
    if (hitTest_) {
        if (const auto window = window_.lock()) {
            recognizers = hitTest_(const_cast<TransformEvent &>(*this), window, sceneReferenceLocation_);
        }
    }
    gestureRecognizers_.emplace(recognizers.begin(), recognizers.end());
    return recognizers;
}

bool TransformEvent::sendEventToGestureRecognizer(GestureRecognizer &recognizer) {
    const auto lifetime = shared_from_this();
    recognizer.componentsChanged({}, *this);
    return true;
}

void TransformEvent::removeGestureRecognizer(const GestureRecognizer &recognizer) {
    if (gestureRecognizers_) {
        std::erase_if(*gestureRecognizers_, [&](const auto &weak) {
            const auto strong = weak.lock();
            return !strong || strong.get() == &recognizer;
        });
    }
}

void TransformEvent::removeGestureRecognizersFromWindows() {
    gestureRecognizers_.reset();
}

void TransformEvent::sendCancelledPhaseAndRemoveGestureRecognizers() {
    const auto lifetime = shared_from_this();
    const auto recognizers = keptGestureRecognizers();
    if (!recognizers.empty() && !settled(phase())) {
        scalePhase_ = TransformPhase::Cancelled;
        rotationPhase_ = TransformPhase::Cancelled;
        translationPhase_ = TransformPhase::Cancelled;
        for (const auto &recognizer : recognizers) {
            if (!recognizer->delivered_) {
                continue;
            }
            const auto deliver = [&] { sendEventToGestureRecognizer(*recognizer); };
            if (deliveryHandler_) {
                deliveryHandler_(*recognizer, deliver);
            } else {
                deliver();
            }
        }
    }
    gestureRecognizers_.reset();
    reset();
}

} // namespace uiui::detail
