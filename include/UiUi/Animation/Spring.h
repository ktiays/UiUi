//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Animation/VectorArithmetic.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>

namespace uiui {
// Value-type spring parameters, ported from Respring.
class Spring {
    public:
    explicit Spring(double duration = 0.5, double bounce = 0);

    // Raw signed frequency: positive for oscillation, zero for critical damping,
    // negative for overdamping. This corresponds to Rust's Spring::new.
    Spring(double angularFrequency, double decayConstant, double mass);

    static Spring fromResponse(double response, double dampingRatio);

    static Spring fromPhysical(double mass, double stiffness, double damping, bool allowOverdamping = false);

    static Spring fromPhysical(double stiffness, double damping) {
        return fromPhysical(1, stiffness, damping);
    }

    static Spring fromSettlingDuration(double settlingDuration, double dampingRatio, double epsilon = 0.001);

    static Spring smooth(double duration = 0.5, double extraBounce = 0);

    static Spring snappy(double duration = 0.5, double extraBounce = 0);

    static Spring bouncy(double duration = 0.5, double extraBounce = 0);

    double angularFrequency() const;

    double decayConstant() const;

    double mass() const;

    double stiffness() const;

    double damping() const;

    double response() const;

    double duration() const;

    double dampingRatio() const;

    double bounce() const;

    bool operator==(const Spring &) const = default;

    double settlingDuration() const;

    double settlingDuration(double target, double initialVelocity, double epsilon) const {
        return settlingDuration<double>(target, initialVelocity, epsilon);
    }

    double settlingDuration(double target, double epsilon = 0.001) const {
        return settlingDuration<double>(target, 0, epsilon);
    }

    double value(double target, double initialVelocity, double time) const {
        return value<double>(target, initialVelocity, time);
    }

    double value(double target, double time) const {
        return value<double>(target, 0, time);
    }

    double velocity(double target, double initialVelocity, double time) const {
        return velocity<double>(target, initialVelocity, time);
    }

    double velocity(double target, double time) const {
        return velocity<double>(target, 0, time);
    }

    double force(double target, double position, double velocity) const {
        return force<double>(target, position, velocity);
    }

    // Matches Respring's estimate, including its 0.1-second search and zero
    // fallback for nonoscillating springs. It is not a strict stopping bound.
    template <VectorArithmeticValue T>
    double
    settlingDuration(const T &target, const std::type_identity_t<T> &initialVelocity, double epsilon) const {
        using Arithmetic = VectorArithmetic<T>;
        if (decayConstant_ == 0) {
            return std::numeric_limits<double>::infinity();
        }
        if (angularFrequency_ <= 0) {
            double bestTime = -1;
            double time = 0;
            double bestDistance = std::numeric_limits<double>::infinity();
            for (int i = 0; i < 1024; ++i) {
                const auto difference = Arithmetic::subtract(value(target, initialVelocity, time), target);
                const double distance = std::sqrt(Arithmetic::magnitudeSquared(difference));
                if (!std::isfinite(distance)) {
                    break;
                }
                if (bestDistance >= epsilon) {
                    if (distance < bestDistance) {
                        bestTime = time;
                        bestDistance = distance;
                    }
                } else if (distance >= epsilon) {
                    bestDistance = std::numeric_limits<double>::infinity();
                } else if (time - bestTime > 1) {
                    return bestTime;
                }
                time += 0.1;
            }
            return 0;
        }
        const auto difference = Arithmetic::subtract(scaled(target, decayConstant_), initialVelocity);
        const double magnitude = std::sqrt(Arithmetic::magnitudeSquared(difference)) +
                                 std::sqrt(Arithmetic::magnitudeSquared(target));
        return std::max(0.0, -std::log(epsilon / magnitude) / decayConstant_);
    }

    template <VectorArithmeticValue T>
    double settlingDuration(const T &target, double epsilon = 0.001) const {
        return settlingDuration(target, VectorArithmetic<T>::zero(), epsilon);
    }

    // Starts at zero; target is an amount of change. Time is in seconds.
    template <VectorArithmeticValue T>
    T value(const T &target, const std::type_identity_t<T> &initialVelocity, double time) const {
        using Arithmetic = VectorArithmetic<T>;
        if (angularFrequency_ > 0) {
            const double angle = angularFrequency_ * time;
            const auto displacement = Arithmetic::add(
                scaled(
                    Arithmetic::subtract(scaled(target, decayConstant_), initialVelocity),
                    std::sin(angle) / angularFrequency_
                ),
                scaled(target, std::cos(angle))
            );
            return Arithmetic::subtract(target, scaled(displacement, std::exp(-decayConstant_ * time)));
        }
        if (angularFrequency_ < 0) {
            const double slow = -angularFrequency_ - decayConstant_;
            const double exp1 = std::exp(slow * time);
            const double exp2 = std::exp((angularFrequency_ - decayConstant_) * time);
            const double factor = (decayConstant_ - angularFrequency_) * exp1 + slow * exp2;
            return Arithmetic::subtract(
                scaled(target, factor / (angularFrequency_ * 2) + 1),
                scaled(initialVelocity, (exp1 - exp2) / (angularFrequency_ * 2))
            );
        }
        const auto displacement = Arithmetic::add(
            target, scaled(Arithmetic::subtract(scaled(target, decayConstant_), initialVelocity), time)
        );
        return Arithmetic::subtract(target, scaled(displacement, std::exp(-decayConstant_ * time)));
    }

    template <VectorArithmeticValue T> T value(const T &target, double time) const {
        return value(target, VectorArithmetic<T>::zero(), time);
    }

    template <VectorArithmeticValue T>
    T velocity(const T &target, const std::type_identity_t<T> &initialVelocity, double time) const {
        using Arithmetic = VectorArithmetic<T>;
        if (angularFrequency_ > 0) {
            const double exponential = std::exp(-decayConstant_ * time);
            const double sine = std::sin(angularFrequency_ * time);
            const double cosine = std::cos(angularFrequency_ * time);
            const auto targetTerm =
                scaled(target, (angularFrequency_ * sine + decayConstant_ * cosine) * exponential);
            const double factor =
                (decayConstant_ * sine - angularFrequency_ * cosine) * exponential / angularFrequency_;
            return Arithmetic::add(
                scaled(Arithmetic::subtract(scaled(target, decayConstant_), initialVelocity), factor),
                targetTerm
            );
        }
        if (angularFrequency_ < 0) {
            const double slow = -angularFrequency_ - decayConstant_;
            const double fast = angularFrequency_ - decayConstant_;
            const double term1 = slow * std::exp(slow * time);
            const double term2 = fast * std::exp(fast * time);
            // The derivative of the constant target term is zero.
            const double factor =
                ((decayConstant_ - angularFrequency_) * term1 + slow * term2) / (angularFrequency_ * 2);
            return Arithmetic::subtract(
                scaled(target, factor), scaled(initialVelocity, (term1 - term2) / (angularFrequency_ * 2))
            );
        }
        const double exponential = std::exp(-decayConstant_ * time);
        return Arithmetic::add(
            scaled(
                Arithmetic::subtract(scaled(target, decayConstant_), initialVelocity),
                (decayConstant_ * time - 1) * exponential
            ),
            scaled(target, decayConstant_ * exponential)
        );
    }

    template <VectorArithmeticValue T> T velocity(const T &target, double time) const {
        return velocity(target, VectorArithmetic<T>::zero(), time);
    }

    // Physical force, including mass (divide by mass for acceleration).
    template <VectorArithmeticValue T>
    T force(
        const T &target, const std::type_identity_t<T> &position, const std::type_identity_t<T> &velocity
    ) const {
        using Arithmetic = VectorArithmetic<T>;
        return Arithmetic::add(
            scaled(Arithmetic::subtract(target, position), stiffness()), scaled(velocity, -damping())
        );
    }

    // Retains velocity across target changes. Output references must be distinct.
    template <VectorArithmeticValue T>
    void
    update(T &position, T &currentVelocity, const std::type_identity_t<T> &target, double deltaTime) const {
        if (&position == &currentVelocity) {
            throw std::invalid_argument("Spring position and velocity must be distinct values");
        }
        const auto delta = VectorArithmetic<T>::subtract(target, position);
        const auto nextVelocity = velocity(delta, currentVelocity, deltaTime);
        const auto deltaValue = value(delta, currentVelocity, deltaTime);
        VectorArithmetic<T>::addAssign(position, deltaValue);
        currentVelocity = nextVelocity;
    }

    private:
    double angularFrequency_;
    double decayConstant_;
    double mass_;
};
} // namespace uiui

template <> struct std::hash<uiui::Spring> {
    std::size_t operator()(const uiui::Spring &spring) const noexcept {
        const auto hash = std::hash<double>{};
        std::size_t result = hash(spring.angularFrequency());
        result ^= hash(spring.decayConstant()) + 0x9e3779b9 + (result << 6) + (result >> 2);
        result ^= hash(spring.mass()) + 0x9e3779b9 + (result << 6) + (result >> 2);
        return result;
    }
};
