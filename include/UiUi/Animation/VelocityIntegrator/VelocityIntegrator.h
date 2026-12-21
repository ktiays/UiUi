//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Scene/Layer.h"
#include <deque>
#include <optional>

namespace uiui {
// Explicit position sampling with independently configurable motion filters.
class VelocityIntegrator {
    public:
    struct Configuration {
        size_t maximumSampleCount = 20;
        double hysteresisTimeInterval = 0.05;
        double positionSmoothing = 1;
        double velocitySmoothing = 1;
        double accelerationSmoothing = 1;
        bool directionlessAcceleration = false;
        bool useSampleWindowForDifferentiation = true;
    };

    VelocityIntegrator();

    explicit VelocityIntegrator(Configuration configuration);

    struct Sample {
        ipr::Point velocity;
        ipr::Point acceleration;
    };

    Sample sample(ipr::Point position, double timestamp);

    void reset();

    bool hasVelocity() const;

    ipr::Point position() const;

    ipr::Point offset() const;

    size_t sampleCount() const {
        return samples_.size();
    }

    private:
    struct Entry {
        double timestamp;
        ipr::Point position;
        ipr::Point displacement;
        Sample motion;
    };

    Configuration configuration_;
    std::deque<Entry> samples_;
    std::optional<ipr::Point> positionFilter_;
    std::optional<ipr::Point> velocityFilter_;
    std::optional<ipr::Point> accelerationFilter_;
};
} // namespace uiui
