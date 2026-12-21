//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/RotationGestureRecognizer/RotationGestureRecognizer.h"
#include "Source/Gestures/Internal/TransformAnalyzer.h"
#include "Source/Gestures/Internal/ContactGeometry.h"
#include <numbers>
#include <stdexcept>
#include "UiUi/Views/View/View.h"
#include "UiUi/Events/Internal/TransformEvent/TransformEvent.h"

namespace uiui {
struct RotationGestureRecognizer::Tracking {
    std::map<uint64_t, ipr::Point> points_;
    std::map<uint64_t, ipr::Point> retainedPoints_;
    std::array<uint64_t, 2> pair_{};
    bool hasPair_ = false;
    detail::TransformAnalyzer analyzer_;
    double timestamp_ = 0, rawVelocity_ = 0, velocity_ = 0;
    double distance_ = 0;
    double angle_ = 0, base_ = 0;
    int turns_ = 0;
    // The driver's _anchorPoint, in the window's coordinates, once a transform event set it.
    std::optional<ipr::Point> anchor_;

    std::array<ipr::Point, 2> pairPoints() const {
        return {retainedPoints_.at(pair_[0]), retainedPoints_.at(pair_[1])};
    }
};

RotationGestureRecognizer::RotationGestureRecognizer() : tracking_(std::make_unique<Tracking>()) {}

RotationGestureRecognizer::~RotationGestureRecognizer() = default;

double RotationGestureRecognizer::velocity() const {
    return tracking_->velocity_;
}

std::optional<ipr::Point>
RotationGestureRecognizer::locationInView(const std::shared_ptr<View> &target) const {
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

void RotationGestureRecognizer::reset() {
    *tracking_ = Tracking{};
    rotation_ = 0;
}

void RotationGestureRecognizer::setRotation(double value) {
    if (!std::isfinite(value)) {
        throw std::invalid_argument("Rotation must be finite");
    }
    tracking_->base_ = tracking_->angle_ + value - tracking_->turns_ * 2 * std::numbers::pi;
    rotation_ = value;
}

void RotationGestureRecognizer::pointerEvent(const PointerEvent &event) {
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
            const double angle = std::atan2(p[0].y - p[1].y, p[1].x - p[0].x);
            t.base_ = angle + (t.base_ - t.angle_);
            t.angle_ = angle;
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
    t.retainedPoints_[event.identifier] = event.location;
    t.points_.erase(event.identifier);
    if (event.phase == PointerPhase::Cancelled) {
        setState(isRecognizing() ? GestureState::Cancelled : GestureState::Failed);
        return;
    }
    if (t.points_.empty()) {
        setState(isRecognizing() ? GestureState::Ended : GestureState::Failed);
    }
}

void RotationGestureRecognizer::touchesMoved(const Touches &touches, const Event &) {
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

void RotationGestureRecognizer::movePair(const std::vector<PointerEvent> &samples) {
    auto &t = *tracking_;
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
    const int dominant = t.analyzer_.analyze(p, previous, .25, .25, 1);
    const double angle = std::atan2(p[0].y - p[1].y, p[1].x - p[0].x);
    const double delta = angle - t.angle_;
    const int oldTurns = t.turns_;
    if (std::abs(delta) > std::numbers::pi / 2) {
        t.turns_ += delta < 0 ? -1 : 1;
    }
    if (!isRecognizing()) {
        const double fraction =
            t.distance_ > 0 ? std::min(std::abs((distance - t.distance_) / t.distance_), 1.0) : 1;
        const double hysteresis = (5.0 + 5.0 * std::sqrt(fraction)) * (std::numbers::pi / 180.0);
        if (std::abs(t.base_ - angle) <= hysteresis) {
            return;
        }
        t.base_ -= t.base_ > angle ? hysteresis : -hysteresis;
    }
    double raw = t.rawVelocity_;
    if (dominant == 3) {
        const double dt = timestamp - t.timestamp_;
        if (dt > 0) {
            raw = (t.angle_ - angle + (t.turns_ - oldTurns) * 2 * std::numbers::pi) / dt;
        }
    } else {
        t.base_ += delta;
        raw = 0;
    }
    t.angle_ = angle;
    t.timestamp_ = timestamp;
    t.velocity_ = t.rawVelocity_ == 0 ? raw : .75 * t.rawVelocity_ + .25 * raw;
    t.rawVelocity_ = raw;
    rotation_ = t.base_ - t.angle_ + t.turns_ * 2 * std::numbers::pi;
    if (isRecognizing()) {
        setState(GestureState::Changed);
    } else if (dominant == 3) {
        setState(GestureState::Began);
    }
}

void RotationGestureRecognizer::transformChangedWithEvent(const detail::TransformEvent &event) {
    auto &t = *tracking_;
    t.anchor_ = event.locationInView(nullptr).value_or(ipr::Point{});
    switch (event.phase()) {
        case TransformPhase::Began:
            t.base_ = 0;
            t.timestamp_ = event.timestamp();
            break;
        case TransformPhase::Changed: {
            const double previousVelocity = t.rawVelocity_;
            const int previousTurns = t.turns_;
            const double rotation = event.rotation();
            const double current = t.angle_;
            const double timestamp = event.timestamp();
            const double lastTouchTime = std::exchange(t.timestamp_, timestamp);
            if (std::abs(rotation - current) > std::numbers::pi / 2) {
                t.turns_ += rotation - current >= 0 ? 1 : -1;
            }
            constexpr double oneDegree = std::numbers::pi / 180.0;
            const bool recognizes = state() != GestureState::Possible || std::abs(rotation) > oneDegree;
            if (recognizes) {
                const double interval = timestamp - lastTouchTime;
                t.angle_ = rotation;
                if (interval > 0 && current != rotation) {
                    t.rawVelocity_ =
                        (current - rotation + (t.turns_ - previousTurns) * 2 * std::numbers::pi) / interval;
                }
                rotation_ = t.base_ - t.angle_ + t.turns_ * 2 * std::numbers::pi;
            }
            t.velocity_ =
                previousVelocity != 0 ? previousVelocity * .75 + t.rawVelocity_ * .25 : t.rawVelocity_;
            if (recognizes && state() == GestureState::Possible) {
                setState(GestureState::Began);
            }
            break;
        }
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
} // namespace uiui
