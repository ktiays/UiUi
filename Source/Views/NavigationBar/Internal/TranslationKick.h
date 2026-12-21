//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Views/NavigationBar/Internal/ButtonTransition.h"
#include "Scene/Layer.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace uiui::detail::navigationBar {
// Translation kick effect for matched platter insertions: pushes the source and inserted platter by a
// fraction of the offset between them (factor 6), then springs back to zero.
class TranslationKick {
    public:
    // Appends an offset between matched shapes and restarts the kick animation.
    void start(ipr::Point offset) {
        offsets_.push_back(offset);
        elapsed_ = 0;
        active_ = true;
    }

    void reset() {
        *this = TranslationKick();
    }

    // Mean of accumulated offsets divided by the kick factor.
    ipr::Point kickDistance() const {
        if (offsets_.empty()) {
            return {};
        }
        ipr::Point sum;
        for (const auto &offset : offsets_) {
            sum.x += offset.x;
            sum.y += offset.y;
        }
        const double count = double(offsets_.size());
        return {sum.x / count / kickFactor, sum.y / count / kickFactor};
    }

    // Animates toward the kick distance after the initial delay, then returns to zero after the return
    // delay, retargeting value and velocity smoothly across the phase boundary.
    bool advance(double delta) {
        if (!active_) {
            return false;
        }
        const double previous = elapsed_;
        elapsed_ += std::max(0.0, delta);
        const auto distance = kickDistance();
        const Spring offsetSpring(.25, 0);
        const Spring returnSpring(.5, .166);
        bool pending = elapsed_ < returnDelay;
        const auto run = [&](double from, double to, const Spring &spring, ipr::Point target) {
            const double step = std::max(0.0, std::min(elapsed_, to) - std::max(previous, from));
            x_.target = target.x;
            y_.target = target.y;
            if (step > 0) {
                x_.advance(spring, step);
                y_.advance(spring, step);
            }
        };
        run(offsetDelay, returnDelay, offsetSpring, distance);
        if (elapsed_ >= returnDelay) {
            run(returnDelay, elapsed_, returnSpring, {});
            const bool xMoving = std::abs(x_.value) >= 0.0001 || std::abs(x_.velocity) >= 0.001;
            const bool yMoving = std::abs(y_.value) >= 0.0001 || std::abs(y_.velocity) >= 0.001;
            pending = xMoving || yMoving;
        }
        if (!pending) {
            reset();
        }
        return pending;
    }

    // The KickEffect's translation.
    ipr::Point translation() const {
        return {x_.value, y_.value};
    }

    bool isActive() const {
        return active_;
    }

    private:
    static constexpr double offsetDelay = .05;
    static constexpr double returnDelay = .15;
    static constexpr double kickFactor = 6;

    std::vector<ipr::Point> offsets_;
    SpringValue x_;
    SpringValue y_;
    double elapsed_ = 0;
    bool active_ = false;
};
} // namespace uiui::detail::navigationBar
