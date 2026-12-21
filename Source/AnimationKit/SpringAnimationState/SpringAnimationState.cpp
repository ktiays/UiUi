//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/AnimationKit/SpringAnimationState/SpringAnimationState.h"
#include <cmath>
#include <numbers>

namespace uiui::detail::animationKit {
void SpringAnimationState::reset(double value) {
    model_ = presented_ = value;
    running_ = false;
    velocity_ = 0;
}

void SpringAnimationState::setTarget(double target, double dampingRatio, double response) {
    model_ = target;
    if (!running_) {
        running_ = true;
        value_ = presented_;
        velocity_ = 0;
    }
    const double naturalFrequency = 2.0 * std::numbers::pi / response;
    stiffness_ = naturalFrequency * naturalFrequency;
    damping_ = 2.0 * naturalFrequency * dampingRatio;
}

void SpringAnimationState::retargetKeepingSpring(double target) {
    if (running_) {
        model_ = target;
    } else {
        reset(target);
    }
}

bool SpringAnimationState::advance(double dt, double epsilonSquared) {
    if (!running_) {
        return false;
    }
    const double displacement = value_ - model_;
    const double v = velocity_;
    if (displacement != 0.0 || v != 0.0) {
        const double w0 = std::sqrt(stiffness_);
        const double decay = damping_ * 0.5;
        const double envelope = std::exp(-decay * dt);
        double nextDisplacement = 0.0;
        double nextVelocity = 0.0;
        if (decay < w0) {
            const double wd = std::sqrt(w0 * w0 - decay * decay);
            const double s = std::sin(wd * dt);
            const double c = std::cos(wd * dt);
            const double b = (v + decay * displacement) / wd;
            const double oscillation = displacement * c + b * s;
            nextDisplacement = envelope * oscillation;
            nextVelocity = envelope * (wd * (b * c - displacement * s) - decay * oscillation);
        } else if (decay > w0) {
            const double wd = std::sqrt(decay * decay - w0 * w0);
            const double ch = std::cosh(wd * dt);
            const double sh = std::sinh(wd * dt);
            const double b = (v + decay * displacement) / wd;
            const double combined = displacement * ch + b * sh;
            nextDisplacement = envelope * combined;
            nextVelocity = envelope * (wd * (b * ch + displacement * sh) - decay * combined);
        } else {
            const double b = v + decay * displacement;
            const double combined = displacement + b * dt;
            nextDisplacement = envelope * combined;
            nextVelocity = envelope * (b - decay * combined);
        }
        velocity_ = nextVelocity;
        value_ = model_ + nextDisplacement;
    }
    const double distance = model_ - value_;
    const double scaledVelocity = velocity_ * (damping_ / stiffness_);
    if (distance * distance + scaledVelocity * scaledVelocity <= epsilonSquared) {
        running_ = false;
        velocity_ = 0.0;
        presented_ = model_;
        return false;
    }
    presented_ = value_;
    return true;
}

double SpringAnimationState::presented(std::optional<double> floor) const {
    return floor && presented_ <= *floor ? *floor : presented_;
}
} // namespace uiui::detail::animationKit
