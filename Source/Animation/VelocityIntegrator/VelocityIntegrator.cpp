//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Animation/VelocityIntegrator/VelocityIntegrator.h"
#include <cmath>
#include <limits>
#include <stdexcept>

namespace uiui {
namespace {
ipr::Point filter(ipr::Point input, std::optional<ipr::Point> &previous, double weight) {
    if (previous) {
        input = {
            weight * input.x + (1 - weight) * previous->x, weight * input.y + (1 - weight) * previous->y
        };
    }
    previous = input;
    return input;
}
} // namespace

VelocityIntegrator::VelocityIntegrator() : VelocityIntegrator(Configuration{}) {}

VelocityIntegrator::VelocityIntegrator(Configuration configuration) : configuration_(configuration) {
    const auto validWeight = [](double value) { return std::isfinite(value) && value > 0 && value <= 1; };
    if (configuration.maximumSampleCount < 2 || !std::isfinite(configuration.hysteresisTimeInterval) ||
        configuration.hysteresisTimeInterval <= 0 || !validWeight(configuration.positionSmoothing) ||
        !validWeight(configuration.velocitySmoothing) || !validWeight(configuration.accelerationSmoothing)) {
        throw std::invalid_argument("Invalid velocity integrator configuration");
    }
}

void VelocityIntegrator::reset() {
    samples_.clear();
    positionFilter_.reset();
    velocityFilter_.reset();
    accelerationFilter_.reset();
}

VelocityIntegrator::Sample VelocityIntegrator::sample(ipr::Point point, double timestamp) {
    const auto previous = samples_.empty() ? Sample{} : samples_.back().motion;
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(timestamp)) {
        return previous;
    }
    if (!samples_.empty()) {
        const double dt = timestamp - samples_.back().timestamp;
        if (dt < .0001) {
            return previous;
        }
        if (dt > configuration_.hysteresisTimeInterval) {
            reset();
        }
    }
    const auto position = filter(point, positionFilter_, configuration_.positionSmoothing);
    Entry entry{timestamp, position, {}, {}};
    if (!samples_.empty()) {
        const auto &last =
            configuration_.useSampleWindowForDifferentiation ? samples_.front() : samples_.back();
        const double dt = timestamp - last.timestamp;
        entry.displacement = {
            position.x - samples_.back().position.x, position.y - samples_.back().position.y
        };
        entry.motion.velocity = filter(
            {(position.x - last.position.x) / dt, (position.y - last.position.y) / dt},
            velocityFilter_,
            configuration_.velocitySmoothing
        );
        const auto component = [this](double value) {
            return configuration_.directionlessAcceleration ? std::abs(value) : value;
        };
        entry.motion.acceleration = filter(
            {(component(entry.motion.velocity.x) - component(last.motion.velocity.x)) / dt,
             (component(entry.motion.velocity.y) - component(last.motion.velocity.y)) / dt},
            accelerationFilter_,
            configuration_.accelerationSmoothing
        );
    }
    while (!samples_.empty() &&
           (timestamp - samples_.front().timestamp > configuration_.hysteresisTimeInterval ||
            samples_.size() >= configuration_.maximumSampleCount)) {
        samples_.pop_front();
    }
    samples_.push_back(entry);
    return entry.motion;
}

bool VelocityIntegrator::hasVelocity() const {
    if (samples_.empty()) {
        return false;
    }
    const auto velocity = samples_.back().motion.velocity;
    return std::abs(velocity.x) >= std::numeric_limits<double>::epsilon() ||
           std::abs(velocity.y) >= std::numeric_limits<double>::epsilon();
}

ipr::Point VelocityIntegrator::position() const {
    return samples_.empty() ? ipr::Point{} : samples_.back().position;
}

ipr::Point VelocityIntegrator::offset() const {
    ipr::Point result{};
    for (const auto &entry : samples_) {
        result.x += entry.displacement.x;
        result.y += entry.displacement.y;
    }
    return result;
}
} // namespace uiui
