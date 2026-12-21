//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/PinchGestureRecognizer/PinchGestureRecognizer.h"
#include "Source/Gestures/Internal/TransformAnalyzer.h"
#include "Source/Gestures/Internal/ContactGeometry.h"
#include <numbers>
#include <stdexcept>
#include "UiUi/Views/View/View.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/Internal/TransformEvent/TransformEvent.h"

namespace uiui {
struct PinchGestureRecognizer::Tracking {
    std::map<uint64_t, ipr::Point> points_;
    std::map<uint64_t, ipr::Point> retainedPoints_;
    std::array<uint64_t, 2> pair_{};
    bool hasPair_ = false;
    detail::TransformAnalyzer analyzer_;
    double timestamp_ = 0, rawVelocity_ = 0, velocity_ = 0;
    double distance_ = 0, reference_ = 0, initialValue_ = 1, lastPositiveInterval_ = 0;
    // The driver's _anchorPoint, in the window's coordinates, once a transform event set it.
    std::optional<ipr::Point> anchor_;

    std::array<ipr::Point, 2> pairPoints() const {
        return {retainedPoints_.at(pair_[0]), retainedPoints_.at(pair_[1])};
    }
};

PinchGestureRecognizer::PinchGestureRecognizer() : tracking_(std::make_unique<Tracking>()) {}

PinchGestureRecognizer::~PinchGestureRecognizer() = default;

double PinchGestureRecognizer::velocity() const {
    return tracking_->velocity_;
}

std::optional<ipr::Point> PinchGestureRecognizer::locationInView(const std::shared_ptr<View> &target) const {
    if (activeTouchesEvent()) {
        return GestureRecognizer::locationInView(target);
    }
    auto root = view();
    if (!root) {
        return std::nullopt;
    }
    while (root->superview()) {
        root = root->superview();
    }
    const auto anchor = tracking_->anchor_.value_or(ipr::Point{});
    return target ? root->convertPointToView(anchor, target) : std::optional(anchor);
}

void PinchGestureRecognizer::reset() {
    *tracking_ = Tracking{};
    scale_ = 1;
}

void PinchGestureRecognizer::setScale(double value) {
    if (!std::isfinite(value) || value <= 0) {
        throw std::invalid_argument("Scale must be finite and positive");
    }
    if (tracking_->hasPair_) {
        tracking_->reference_ *= scale_ / value;
    }
    tracking_->initialValue_ = value;
    scale_ = value;
}

void PinchGestureRecognizer::pointerEvent(const PointerEvent &event) {
    auto &t = *tracking_;
    if (event.phase == PointerPhase::Began) {
        t.points_[event.identifier] = event.location;
        t.retainedPoints_[event.identifier] = event.location;
        if (t.points_.size() == 2) {
            auto it = t.points_.begin();
            t.pair_[0] = it->first;
            t.pair_[1] = std::next(it)->first;
            t.hasPair_ = true;
            const auto p = t.pairPoints();
            t.distance_ = detail::contactDistance(p[0], p[1]);
            t.timestamp_ = event.timestamp;
            t.initialValue_ = scale_;
            t.reference_ = t.distance_ / scale_;
        }
        return;
    }
    if (!t.points_.contains(event.identifier)) {
        return;
    }
    if (event.phase == PointerPhase::Moved) {
        movePair({event});
        return;
    }
    if (t.points_.size() == 2) {
        auto it = t.points_.begin();
        t.pair_ = {it->first, std::next(it)->first};
    }
    t.retainedPoints_[event.identifier] = event.location;
    t.points_[event.identifier] = event.location;
    t.points_.erase(event.identifier);
    if (t.points_.empty()) {
        setState(
            isRecognizing()
                ? (event.phase == PointerPhase::Cancelled ? GestureState::Cancelled : GestureState::Ended)
                : GestureState::Failed
        );
    }
}

void PinchGestureRecognizer::touchesMoved(const Touches &touches, const Event &) {
    std::vector<PointerEvent> samples;
    for (const auto &touch : touches) {
        if (auto sample = touch->pointerEvent(); tracking_->points_.contains(sample.identifier)) {
            samples.push_back(sample);
        }
    }
    if (!samples.empty()) {
        movePair(samples);
    }
}

void PinchGestureRecognizer::movePair(const std::vector<PointerEvent> &samples) {
    auto &t = *tracking_;
    if (t.points_.size() == 2) {
        auto it = t.points_.begin();
        t.pair_ = {it->first, std::next(it)->first};
    }
    const auto previous = t.hasPair_ ? t.pairPoints() : std::array<ipr::Point, 2>{};
    for (const auto &sample : samples) {
        t.retainedPoints_[sample.identifier] = sample.location;
        t.points_[sample.identifier] = sample.location;
    }
    const double timestamp = samples.back().timestamp;
    if (t.points_.size() != 2 || !t.hasPair_) {
        return;
    }
    const auto p = t.pairPoints();
    const double distance = detail::contactDistance(p[0], p[1]);
    if (distance <= 0) {
        return;
    }
    const int dominant = t.analyzer_.analyze(p, previous, .5, 4, .5);
    if (!isRecognizing()) {
        if (std::abs(t.reference_ * t.initialValue_ - distance) <= 8) {
            return;
        }
        t.reference_ += (t.reference_ > distance ? -8 : 8) / t.initialValue_;
    }
    if (t.reference_ <= 0) {
        return;
    }
    const double before = scale_;
    double raw = 0;
    if (dominant == 2) {
        scale_ = distance / t.reference_;
        double dt = timestamp - t.timestamp_;
        if (dt > 0) {
            t.lastPositiveInterval_ = dt;
        }
        if (dt == 0) {
            dt = t.lastPositiveInterval_;
        }
        if (dt > 0) {
            raw = (scale_ - before) / dt;
        }
    } else {
        t.reference_ = distance / scale_;
    }
    t.velocity_ = t.rawVelocity_ == 0 ? raw : .75 * t.rawVelocity_ + .25 * raw;
    t.rawVelocity_ = raw;
    t.timestamp_ = timestamp;
    setState(isRecognizing() ? GestureState::Changed : GestureState::Began);
}

void PinchGestureRecognizer::transformChangedWithEvent(const detail::TransformEvent &event) {
    auto &t = *tracking_;
    const auto location = event.locationInView(nullptr).value_or(ipr::Point{});
    switch (event.phase()) {
        case TransformPhase::Began:
            t.initialValue_ = scale_;
            t.timestamp_ = event.timestamp();
            t.anchor_ = location;
            break;
        case TransformPhase::Changed:
            applyScale(event.scale() * t.initialValue_, location, event.timestamp());
            break;
        case TransformPhase::Ended:
            setState(isRecognizing() ? GestureState::Ended : GestureState::Failed);
            break;
        case TransformPhase::Cancelled:
            setState(isRecognizing() ? GestureState::Cancelled : GestureState::Failed);
            break;
        case TransformPhase::None:
            break;
    }
}

void PinchGestureRecognizer::applyScale(double scale, ipr::Point location, double timestamp) {
    auto &t = *tracking_;
    const double previousScale = scale_;
    double interval = timestamp - t.timestamp_;
    t.anchor_ = location;
    const double previousVelocity = t.rawVelocity_;
    t.timestamp_ = timestamp;
    scale_ = scale;
    if (interval <= 0) {
        if (interval != 0 || t.lastPositiveInterval_ <= 0) {
            const auto owner = view();
            const auto window = owner ? owner->window() : nullptr;
            const auto scene = window ? window->windowScene() : nullptr;
            interval = 1.0 / (scene ? scene->maximumFramesPerSecond() : 60);
        } else {
            interval = t.lastPositiveInterval_;
        }
    } else {
        t.lastPositiveInterval_ = interval;
    }
    if (scale != previousScale) {
        t.rawVelocity_ = (scale - previousScale) / interval;
    }
    t.velocity_ = previousVelocity != 0 ? previousVelocity * .75 + t.rawVelocity_ * .25 : t.rawVelocity_;
    if (state() == GestureState::Possible) {
        setState(GestureState::Began);
    }
}
} // namespace uiui
