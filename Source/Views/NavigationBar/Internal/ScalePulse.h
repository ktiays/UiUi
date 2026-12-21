//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Views/NavigationBar/Internal/ButtonTransition.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::navigationBar {
class ScalePulse {
    public:
    ScalePulse() {
        for (size_t axis = 0; axis < 2; ++axis) {
            transforms_[0][axis].reset(std::sqrt(1.2));
            transforms_[1][axis].reset(1 / std::sqrt(1.2));
        }
    }

    void reset() {
        *this = ScalePulse();
    }

    // Starts a scale pulse; when `blurContent` is true, briefly blurs the platter content during the pulse.
    void start(bool blurContent) {
        growing_ = 1 - growing_;
        elapsed_ = 0;
        active_ = true;
        blur_.target = blurContent ? 10 : 0;
        for (size_t axis = 0; axis < 2; ++axis) {
            transforms_[growing_][axis].target = std::sqrt(1.2);
            springs_[growing_][axis] = Spring(.292, .5);
        }
    }

    bool advance(double delta) {
        if (!active_) {
            return false;
        }
        const double previous = elapsed_;
        elapsed_ += std::max(0.0, delta);
        bool pending = false;
        for (size_t axis = 0; axis < 2; ++axis) {
            pending |= transforms_[growing_][axis].advance(springs_[growing_][axis], delta);
            const double delay = axis == 0 ? .142 : .113;
            auto &returning = transforms_[1 - growing_][axis];
            const Spring spring(.416, axis == 0 ? .5 : .416);
            // Preserve the previous target until the scheduled return, including on interruption.
            const double before = std::max(0.0, std::min(elapsed_, delay) - previous);
            if (before > 0) {
                returning.advance(springs_[1 - growing_][axis], before);
            }
            if (elapsed_ >= delay) {
                springs_[1 - growing_][axis] = spring;
                returning.target = 1 / std::sqrt(1.2);
                pending |= returning.advance(spring, elapsed_ - std::max(previous, delay));
            } else {
                pending = true;
            }
        }
        // Both blur legs use a 0.416s spring with 0.25 bounce; the return waits for the horizontal delay.
        const Spring blurSpring(.416, .25);
        const double beforeBlurReturn = std::max(0.0, std::min(elapsed_, .142) - previous);
        if (beforeBlurReturn > 0) {
            blur_.advance(blurSpring, beforeBlurReturn);
        }
        if (elapsed_ >= .142) {
            blur_.target = 0;
            pending |= blur_.advance(blurSpring, elapsed_ - std::max(previous, .142));
        } else {
            pending = true;
        }
        active_ = pending;
        return pending;
    }

    // Computes the pulse scale along `axis` for a shape `length` points long. Each phase moves between
    // 1/m and m with m = min(sqrt(1.2), sqrt((length + 16) / length)), capping growth to at most 16 points.
    double scale(size_t axis, double length) const {
        if (!active_) {
            return 1;
        }
        const double base = std::sqrt(1.2);
        const double m = length > 0 ? std::min(base, std::sqrt((length + 16) / length)) : base;
        double result = 1;
        for (const auto &transform : transforms_) {
            // The phase's progress between 1/√1.2 and √1.2, applied to the shape's own range.
            const double progress = (transform[axis].value - 1 / base) / (base - 1 / base);
            result *= 1 / m + progress * (m - 1 / m);
        }
        return result;
    }

    double blurRadius() const {
        return std::max(0.0, blur_.value);
    }

    private:
    SpringValue blur_;
    std::array<std::array<SpringValue, 2>, 2> transforms_;
    std::array<std::array<Spring, 2>, 2> springs_;
    size_t growing_ = 0;
    double elapsed_ = 0;
    bool active_ = false;
};
} // namespace uiui::detail::navigationBar
