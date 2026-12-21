//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace uiui::detail {

// Estimates the presentation targetTimestamp for hosts whose display callback supplies only the frame start
// time (browser requestAnimationFrame, Android Choreographer). Tracks the nominal refresh interval without
// inflating on dropped frames or pauses, and bounds per-tick interval adjustments so targetTimestamp stays
// monotonic and never collapses into a sub-millisecond step.
class FrameTargetClock {
    public:
    static constexpr double minimumInterval = 1.0 / 240.0;
    static constexpr double maximumInterval = 1.0 / 30.0;
    static constexpr double pauseThreshold = 0.1;
    static constexpr double maxIntervalChangeRatio = 0.25;
    static constexpr int slowTicksBeforeSlowerInterval = 4;

    void markPaused() {
        lastTimestamp_.reset();
        slowTickCount_ = 0;
        minSlowInterval_ = std::numeric_limits<double>::infinity();
    }

    double frameInterval() const {
        return frameInterval_;
    }

    double targetTimestamp(double timestamp) {
        if (!std::isfinite(timestamp)) {
            return timestamp;
        }
        if (lastTimestamp_) {
            const double rawDelta = timestamp - *lastTimestamp_;
            if (rawDelta > 0.0 && rawDelta <= pauseThreshold) {
                const double clamped = std::clamp(rawDelta, minimumInterval, maximumInterval);
                if (clamped <= frameInterval_ * 1.25) {
                    slowTickCount_ = 0;
                    minSlowInterval_ = std::numeric_limits<double>::infinity();
                    const double maxDelta = rawDelta * maxIntervalChangeRatio;
                    if (clamped < frameInterval_) {
                        frameInterval_ = std::max(clamped, frameInterval_ - maxDelta);
                    } else {
                        frameInterval_ = std::min(clamped, frameInterval_ + maxDelta);
                    }
                } else {
                    minSlowInterval_ = std::min(minSlowInterval_, clamped);
                    if (++slowTickCount_ >= slowTicksBeforeSlowerInterval) {
                        const double target = std::clamp(minSlowInterval_, minimumInterval, maximumInterval);
                        const double maxDelta = rawDelta * maxIntervalChangeRatio;
                        frameInterval_ = std::min(target, frameInterval_ + maxDelta);
                    }
                }
            } else if (rawDelta > pauseThreshold) {
                slowTickCount_ = 0;
                minSlowInterval_ = std::numeric_limits<double>::infinity();
            }
        }
        lastTimestamp_ = timestamp;
        double target = timestamp + frameInterval_;
        if (lastTargetTimestamp_ && target < *lastTargetTimestamp_) {
            target = *lastTargetTimestamp_;
        }
        lastTargetTimestamp_ = target;
        return target;
    }

    private:
    std::optional<double> lastTimestamp_;
    std::optional<double> lastTargetTimestamp_;
    double frameInterval_ = 1.0 / 60.0;
    int slowTickCount_ = 0;
    double minSlowInterval_ = std::numeric_limits<double>::infinity();
};

} // namespace uiui::detail
