//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Animation/Spring.h"
#include <numbers>

namespace uiui {
namespace {
constexpr double tau = 2 * std::numbers::pi;
} // namespace

Spring::Spring(double duration, double bounce) {
    double factor = -tau;
    double ratio = std::numeric_limits<double>::infinity();
    if (bounce > -1) {
        ratio = 1;
        if (bounce < 0) {
            ratio = 1 / (bounce + 1);
        } else if (bounce != 0) {
            ratio = 0;
            if (bounce <= 1) {
                ratio = 1 - bounce;
            }
        }
        if (ratio <= 1) {
            factor = tau;
        }
    }
    angularFrequency_ = std::sqrt(std::abs(1 - ratio * ratio)) * factor / duration;
    decayConstant_ = ratio * tau / duration;
    mass_ = 1;
}

Spring::Spring(double angularFrequency, double decayConstant, double mass)
    : angularFrequency_(angularFrequency), decayConstant_(decayConstant), mass_(mass) {}

Spring Spring::fromResponse(double response, double dampingRatio) {
    const double factor = dampingRatio > 1 ? -tau : tau;
    return Spring(
        factor * std::sqrt(std::abs(1 - dampingRatio * dampingRatio)) / response,
        tau * dampingRatio / response,
        1
    );
}

Spring Spring::fromPhysical(double mass, double stiffness, double damping, bool allowOverdamping) {
    const double naturalFrequency = std::sqrt(stiffness / mass);
    const double decay = damping / (2 * mass);
    if (decay > naturalFrequency && !allowOverdamping) {
        return Spring(0, naturalFrequency, mass);
    }
    const double oscillation = std::sqrt(std::abs(stiffness / mass - decay * decay));
    return Spring(decay > naturalFrequency ? -oscillation : oscillation, decay, mass);
}

Spring Spring::fromSettlingDuration(double settlingDuration, double dampingRatio, double epsilon) {
    const double ratio = std::clamp(dampingRatio, std::numeric_limits<double>::epsilon(), 1.0);
    const double duration = std::clamp(settlingDuration, 0.01, 10.0);
    const double sine = std::sqrt(1.0 - ratio * ratio);
    const double dampedTime = duration * ratio;
    const auto residual = [&](double omega) {
        if (ratio >= 1.0) {
            const double threshold = omega < 0.0 ? -epsilon : epsilon;
            const double argument = duration * omega;
            return std::exp(-argument) * (argument + 1.0) - threshold;
        }
        return epsilon - std::abs((ratio / sine) * std::exp(-dampedTime * omega));
    };
    const auto derivative = [&](double omega) {
        if (ratio >= 1.0) {
            return -duration * duration * omega * std::exp(-duration * omega);
        }
        return (ratio * ratio * duration / sine) * std::exp(-dampedTime * omega);
    };
    const auto findRoot = [&](double initialMultiplier, int maxIterations, double &result) {
        double current = initialMultiplier / duration;
        double previousStep = 0.0;
        for (int step = 0; step < maxIterations; ++step) {
            const double next = current - residual(current) / derivative(current);
            result = next;
            if (!std::isfinite(next)) {
                return false;
            }
            if (step >= 2 && std::abs(next - current) <= epsilon) {
                return previousStep <= epsilon * 1e5;
            }
            previousStep = current - next;
            current = next;
        }
        return true;
    };
    double root = 0.0;
    if (!findRoot(5.0, 12, root)) {
        findRoot(1.0, 20, root);
    }
    const double decay = root * ratio;
    const double omega = root * sine;
    return Spring(omega, decay, 1.0);
}

Spring Spring::smooth(double duration, double extraBounce) {
    return Spring(duration, extraBounce);
}

Spring Spring::snappy(double duration, double extraBounce) {
    return Spring(duration, 0.15 + extraBounce);
}

Spring Spring::bouncy(double duration, double extraBounce) {
    return Spring(duration, 0.3 + extraBounce);
}

double Spring::angularFrequency() const {
    return angularFrequency_;
}

double Spring::decayConstant() const {
    return decayConstant_;
}

double Spring::mass() const {
    return mass_;
}

double Spring::stiffness() const {
    return mass_ * (angularFrequency_ * std::abs(angularFrequency_) + decayConstant_ * decayConstant_);
}

double Spring::damping() const {
    return decayConstant_ * 2 * mass_;
}

double Spring::response() const {
    return tau / std::sqrt(decayConstant_ * decayConstant_ + angularFrequency_ * std::abs(angularFrequency_));
}

double Spring::duration() const {
    return response();
}

double Spring::dampingRatio() const {
    return decayConstant_ * response() / tau;
}

double Spring::bounce() const {
    const double halfDecay = decayConstant_ / 2;
    const double decaySquared = decayConstant_ * decayConstant_;
    const double frequencySquared = angularFrequency_ * angularFrequency_;
    if (angularFrequency_ >= 0) {
        const double period = -tau / std::sqrt(frequencySquared + decaySquared);
        return period * halfDecay / std::numbers::pi + 1;
    }
    const double period = tau / std::sqrt(decaySquared - frequencySquared);
    return 1 / (period * halfDecay / std::numbers::pi) - 1;
}

double Spring::settlingDuration() const {
    return settlingDuration(1.0, 0.0, 0.001);
}
} // namespace uiui
