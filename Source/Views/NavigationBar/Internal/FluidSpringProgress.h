//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace uiui::detail::navigationBar {
// Unit progress (0 to 1) driven by a semi-implicit spring integrator to track when a container transition
// completes and removed platters can be discarded.
class FluidSpringProgress {
    public:
    FluidSpringProgress() = default;

    // Constructs progress from perceptual response duration and damping ratio (1 - bounce).
    FluidSpringProgress(double response, double dampingRatio)
        : stiffness_(std::min(45000.0, std::pow(2 * std::numbers::pi / response, 2))),
          dampingRatio_(dampingRatio), running_(true) {}

    // Integrates in steps of 1/300 s with half-step velocities, then applies the default completion: the
    // velocity and acceleration both within 0.06 and, the target being nonzero, the value within 1 % of
    // it.
    bool advance(double delta) {
        if (!running_) {
            return false;
        }
        time_ += std::max(0.0, delta);
        constexpr double step = 1.0 / 300;
        const double damping = 2 * dampingRatio_ * std::sqrt(stiffness_);
        while (integrated_ < time_) {
            const double half = acceleration_ * step / 2 + velocity_;
            value_ += half * step;
            acceleration_ = -damping * half + stiffness_ * (1 - value_);
            velocity_ = half + acceleration_ * step / 2;
            integrated_ += step;
        }
        const double rate = std::max(velocity_ * velocity_, acceleration_ * acceleration_);
        const double tolerance = 0.01 * 0.01;
        if (rate <= 0.0036 && (1 - value_) * (1 - value_) <= tolerance) {
            running_ = false;
        }
        return running_;
    }

    bool isRunning() const {
        return running_;
    }

    private:
    double stiffness_ = 0;
    double dampingRatio_ = 1;
    double value_ = 0;
    double velocity_ = 0;
    double acceleration_ = 0;
    double time_ = 0;
    double integrated_ = 0;
    bool running_ = false;
};
} // namespace uiui::detail::navigationBar
