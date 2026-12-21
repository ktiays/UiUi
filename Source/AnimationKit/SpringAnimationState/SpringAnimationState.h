//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <optional>

namespace uiui::detail::animationKit {
// Settling thresholds for animated channels: the squared distance in value and scaled velocity below
// which a spring ends.
namespace settling {
// Coarse threshold for displacement amount and lensing height.
inline constexpr double coarseFloat = 0.05 * 0.05;

// Pixel-scaled threshold, (1 / pointScale)^2, for blur radii and corner radii.
constexpr double scaledFloat(double pointScale) {
    return 1 / (pointScale * pointScale);
}

// Transform scale settling threshold.
inline constexpr double transformScale = 0.001 * 0.001;
} // namespace settling

// One key path animated by AnimationKit's in-process animation manager: the model value, the value
// presented, and the running spring. A change inside an animation retargets a running spring, keeping its
// value and velocity and replacing its parameters; otherwise a spring starts at the presented value at
// rest. Each tick evaluates the closed-form damped oscillator from the current state, and the spring ends
// once (target − value)² + (velocity · c / k)² is within the value type's threshold; the layer then
// presents its model value again.
class SpringAnimationState {
    public:
    explicit SpringAnimationState(double value = 0) : model_(value), presented_(value) {}

    // Presents `value` without animation, ending a running spring.
    void reset(double value);

    // Sets the model value inside an animation with the spring's damping ratio and response, the
    // response already multiplied by the settings' speed.
    void setTarget(double target, double dampingRatio, double response);

    // A retarget-only change: a running spring keeps its parameters, value and velocity and takes the new
    // target; without one the value is presented at once.
    void retargetKeepingSpring(double target);

    // Advances a running spring by `dt`; false once it has ended (or none runs).
    bool advance(double dt, double epsilonSquared);

    // The presented value, clamped below by `floor` (for example, keeping blur radii non-negative);
    // the underlying spring state itself is not clamped.
    double presented(std::optional<double> floor = std::nullopt) const;

    double model() const {
        return model_;
    }

    bool isRunning() const {
        return running_;
    }

    private:
    double model_;
    double presented_;
    bool running_ = false;
    double value_ = 0;
    double velocity_ = 0;
    double stiffness_ = 0;
    double damping_ = 0;
};
} // namespace uiui::detail::animationKit
