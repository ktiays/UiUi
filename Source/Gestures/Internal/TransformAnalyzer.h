//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Scene/Layer.h"
#include <array>
#include <cmath>

namespace uiui::detail {
class TransformAnalyzer {
    public:
    int analyze(
        const std::array<ipr::Point, 2> &points,
        const std::array<ipr::Point, 2> &previous,
        double translationWeight,
        double pinchWeight,
        double rotationWeight
    ) {
        const ipr::Point center{(points[0].x + points[1].x) / 2, (points[0].y + points[1].y) / 2};
        double dx = 0, dy = 0, radial = 0, tangential = 0;
        for (size_t i = 0; i < 2; ++i) {
            const double mx = points[i].x - previous[i].x, my = points[i].y - previous[i].y;
            dx += mx;
            dy += my;
            const double rx = points[i].x - center.x, ry = points[i].y - center.y;
            const double radius = std::hypot(rx, ry);
            if (radius == 0) {
                continue;
            }
            const double ux = rx / radius, uy = ry / radius;
            radial += mx * ux + my * uy;
            tangential += mx * uy - my * ux;
        }
        dx /= 2;
        dy /= 2;
        translation_ = 0.6 * translation_ + 0.4 * std::hypot(dx, dy);
        pinch_ = .6 * pinch_ + .2 * radial;
        rotation_ = .6 * rotation_ + .2 * tangential;
        const double t = std::abs(translation_) * translationWeight;
        const double p = std::abs(pinch_) * pinchWeight;
        const double r = std::abs(rotation_) * rotationWeight;
        const auto exceeds = [](double a, double b) { return b == 0 || a / b > 1.4; };
        if (exceeds(t, p) && exceeds(t, r)) {
            return 1;
        }
        if (exceeds(p, t) && exceeds(p, r)) {
            return 2;
        }
        if (exceeds(r, t) && exceeds(r, p)) {
            return 3;
        }
        return 0;
    }

    private:
    double translation_ = 0, pinch_ = 0, rotation_ = 0;
};
} // namespace uiui::detail
