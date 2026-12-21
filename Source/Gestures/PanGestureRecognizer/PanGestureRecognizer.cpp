//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include <cmath>
#include <algorithm>
#include <limits>
#include <stdexcept>
#include "UiUi/Views/View/View.h"

namespace uiui {

namespace {

ipr::Point centroid(const std::map<uint64_t, ipr::Point> &points) {
    ipr::Point result;
    for (const auto &[identifier, point] : points) {
        result.x += point.x;
        result.y += point.y;
    }
    if (!points.empty()) {
        result.x /= points.size();
        result.y /= points.size();
    }
    return result;
}

} // namespace

void PanGestureRecognizer::reset() {
    points_.clear();
    previousCentroid_ = {};
    translation_ = {};
    previousTimestamp_ = 0;
    travel_ = {};
    velocitySample_.reset();
    previousVelocitySample_.reset();
}

void PanGestureRecognizer::setMinimumNumberOfTouches(unsigned count) {
    if (!count || count > maximumTouches_) {
        throw std::invalid_argument("Invalid minimum touch count");
    }
    minimumTouches_ = count;
}

void PanGestureRecognizer::setMaximumNumberOfTouches(unsigned count) {
    if (count < minimumTouches_) {
        throw std::invalid_argument("Invalid maximum touch count");
    }
    maximumTouches_ = count;
}

void PanGestureRecognizer::setTranslation(ipr::Point translation) {
    if (!std::isfinite(translation.x) || !std::isfinite(translation.y)) {
        throw std::invalid_argument("Translation must be finite");
    }
    translation_ = translation;
}

bool PanGestureRecognizer::setTranslation(ipr::Point translation, const std::shared_ptr<View> &source) {
    if (!source) {
        setTranslation(translation);
        return true;
    }
    auto root = view();
    if (!root) {
        return false;
    }
    while (root->superview()) {
        root = root->superview();
    }
    const auto a = source->convertPointToView({}, root);
    const auto b = source->convertPointToView(translation, root);
    if (!a || !b) {
        return false;
    }
    setTranslation({b->x - a->x, b->y - a->y});
    return true;
}

void PanGestureRecognizer::setHysteresis(double hysteresis) {
    if (!std::isfinite(hysteresis) || hysteresis < 0) {
        throw std::invalid_argument("Hysteresis must be finite and nonnegative");
    }
    hysteresis_ = hysteresis;
}

void PanGestureRecognizer::removeHysteresisFromTranslation() {
    const double h = movementThreshold();
    translation_.x -= std::clamp(translation_.x, -h, h);
    translation_.y -= std::clamp(translation_.y, -h, h);
}

double PanGestureRecognizer::movementThreshold() const {
    double hysteresis = hysteresis_;
    if (const auto event = activeEventOfType(EventType::Scroll);
        event && static_cast<const detail::ScrollEvent &>(*event).scrollType() == ScrollType::Discrete) {
        // DiscreteScrollHysteresisScale.
        hysteresis *= 0.0001;
    }
    return hysteresis;
}

bool PanGestureRecognizer::shouldTryToBegin(ipr::Point movement) {
    const double threshold = movementThreshold();
    if (shouldTryToBeginEventType_ == EventType::Touches && points_.size() < minimumTouches_) {
        return false;
    }
    return std::abs(movement.x) >= threshold || std::abs(movement.y) >= threshold;
}

ipr::Point PanGestureRecognizer::adjustedMovement(ipr::Point movement, double) {
    return movement;
}

void PanGestureRecognizer::restartMovement() {
    travel_ = {};
    translation_ = {};
}

void PanGestureRecognizer::willBeginAfterSatisfyingFailureRequirements() {
    setTranslation({});
}

namespace {
std::optional<ipr::Point>
convertVector(const std::shared_ptr<View> &owner, const std::shared_ptr<View> &target, ipr::Point vector) {
    if (!owner) {
        return std::nullopt;
    }
    auto root = owner;
    while (root->superview()) {
        root = root->superview();
    }
    if (!target) {
        return vector;
    }
    const auto a = root->convertPointToView({}, target);
    const auto b = root->convertPointToView(vector, target);
    if (!a || !b) {
        return std::nullopt;
    }
    return ipr::Point{b->x - a->x, b->y - a->y};
}
} // namespace

std::optional<ipr::Point> PanGestureRecognizer::translationInView(const std::shared_ptr<View> &target) const {
    return convertVector(view(), target, translation_);
}

ipr::Point PanGestureRecognizer::convertVelocitySample(const std::optional<VelocitySample> &sample) {
    if (!sample || sample->dt < .001) {
        return {};
    }
    return {sample->displacement.x / sample->dt, sample->displacement.y / sample->dt};
}

ipr::Point PanGestureRecognizer::velocity() const {
    auto result = convertVelocitySample(velocitySample_);
    if (previousVelocitySample_ && previousVelocitySample_->dt > std::numeric_limits<float>::epsilon()) {
        const auto previous = convertVelocitySample(previousVelocitySample_);
        result = {result.x * .2 + previous.x * .8, result.y * .2 + previous.y * .8};
    }
    return result;
}

std::optional<ipr::Point>
PanGestureRecognizer::vectorInView(ipr::Point vector, const std::shared_ptr<View> &target) const {
    return convertVector(view(), target, vector);
}

std::optional<ipr::Point> PanGestureRecognizer::velocityInView(const std::shared_ptr<View> &target) const {
    return convertVector(view(), target, velocity());
}

void PanGestureRecognizer::centroidMovedTo(ipr::Point location, double timestamp) {
    // _adjustSceneReferenceLocation: is adjustedMovement.
    const auto delta =
        adjustedMovement({location.x - previousCentroid_.x, location.y - previousCentroid_.y}, timestamp);
    const double dt = timestamp - previousTimestamp_;
    if (dt > 0) {
        previousVelocitySample_ = velocitySample_;
        velocitySample_ = VelocitySample{delta, dt};
    }
    translation_.x += delta.x;
    translation_.y += delta.y;
    travel_.x += delta.x;
    travel_.y += delta.y;
    previousCentroid_ = location;
    previousTimestamp_ = timestamp;
}

std::optional<ipr::Point> PanGestureRecognizer::locationInView(const std::shared_ptr<View> &target) const {
    auto root = view();
    if (!root) {
        return std::nullopt;
    }
    while (root->superview()) {
        root = root->superview();
    }
    return target ? root->convertPointToView(previousCentroid_, target) : std::optional(previousCentroid_);
}

void PanGestureRecognizer::touchesMoved(const Touches &touches, const Event &event) {
    Touches ordered;
    for (const auto &touch : touches) {
        if (!points_.contains(touch->identifier())) {
            ordered.push_back(touch);
        }
    }
    const size_t untracked = ordered.size();
    for (const auto &touch : touches) {
        if (points_.contains(touch->identifier())) {
            ordered.push_back(touch);
        }
    }
    deferredMoves_ = ordered.size() > untracked ? ordered.size() - untracked - 1 : 0;
    GestureRecognizer::touchesMoved(ordered, event);
    deferredMoves_ = 0;
}

void PanGestureRecognizer::pointerEvent(const PointerEvent &event) {
    if (event.phase == PointerPhase::Began) {
        if (points_.size() >= maximumTouches_) {
            if (!isRecognizing()) {
                setState(GestureState::Failed);
            }
            return;
        }
        const auto old = centroid(points_);
        const bool first = points_.empty();
        points_[event.identifier] = event.location;
        const auto next = centroid(points_);
        if (first) {
            previousCentroid_ = next;
            previousTimestamp_ = event.timestamp;
        } else {
            previousCentroid_.x += next.x - old.x;
            previousCentroid_.y += next.y - old.y;
        }
        return;
    }
    if (!points_.contains(event.identifier)) {
        return;
    }
    points_[event.identifier] = event.location;
    if (event.phase == PointerPhase::Ended || event.phase == PointerPhase::Cancelled) {
        points_.erase(event.identifier);
        if (points_.empty()) {
            setState(
                isRecognizing()
                    ? (event.phase == PointerPhase::Cancelled ? GestureState::Cancelled : GestureState::Ended)
                    : GestureState::Failed
            );
        } else {
            const auto after = centroid(points_);
            previousCentroid_ = after;
        }
        return;
    }
    if (deferredMoves_ > 0) {
        --deferredMoves_;
        return;
    }
    centroidMovedTo(centroid(points_), event.timestamp);
    if (state() == GestureState::Possible && shouldTryToBegin(travel_)) {
        removeHysteresisFromTranslation();
        setState(GestureState::Began);
    }
}

bool PanGestureRecognizer::shouldReceiveEvent(const Event &event) const {
    if (event.type() == EventType::Scroll) {
        const auto mask = static_cast<unsigned>(allowedScrollTypesMask_);
        const auto type = static_cast<unsigned>(static_cast<const detail::ScrollEvent &>(event).scrollType());
        return mask != 0 && (mask & (1u << type)) != 0;
    }
    return GestureRecognizer::shouldReceiveEvent(event);
}

void PanGestureRecognizer::scrollingChangedWithEvent(const detail::ScrollEvent &event) {
    switch (event.phase()) {
        case ScrollPhase::Began: {
            const auto location = event.locationInView(nullptr).value_or(ipr::Point{});
            previousCentroid_ = location;
            previousTimestamp_ = event.timestamp();
            if (event.scrollType() == ScrollType::Discrete) {
                processScrollPhaseChanged(event);
            }
            break;
        }
        case ScrollPhase::Changed:
            processScrollPhaseChanged(event);
            break;
        case ScrollPhase::Ended:
            if (!isRecognizing()) {
                // scrollEnded
                setState(GestureState::Failed);
                break;
            }
            // DurationBetweenScrollChangeAndEndEventsToResetVelocity.
            if (event.timestamp() - previousTimestamp_ > 0.13) {
                velocitySample_.reset();
                previousVelocitySample_.reset();
            }
            setState(GestureState::Ended);
            break;
        case ScrollPhase::Cancelled:
            // scrollCancelled
            setState(isRecognizing() ? GestureState::Cancelled : GestureState::Failed);
            break;
        case ScrollPhase::MayBegin:
        case ScrollPhase::None:
            break;
    }
}

void PanGestureRecognizer::processScrollPhaseChanged(const detail::ScrollEvent &event) {
    const auto delta = event.adjustedDeltaForPan(true, true);
    if (delta.x != 0 || delta.y != 0) {
        centroidMovedTo({previousCentroid_.x + delta.x, previousCentroid_.y + delta.y}, event.timestamp());
    }
    const auto type = std::exchange(shouldTryToBeginEventType_, EventType::Scroll);
    const bool begins = state() == GestureState::Possible && shouldTryToBegin(travel_);
    shouldTryToBeginEventType_ = type;
    if (begins) {
        removeHysteresisFromTranslation();
        setState(GestureState::Began);
    }
}

} // namespace uiui
