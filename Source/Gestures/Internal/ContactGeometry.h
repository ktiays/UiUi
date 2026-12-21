//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "Scene/Layer.h"
#include <map>
#include <cstdint>
#include <cmath>

namespace uiui::detail {
inline ipr::Point contactCentroid(const std::map<uint64_t, ipr::Point> &points) {
    ipr::Point result;
    for (const auto &[id, p] : points) {
        result.x += p.x;
        result.y += p.y;
    }
    if (!points.empty()) {
        result.x /= points.size();
        result.y /= points.size();
    }
    return result;
}

inline double contactDistance(ipr::Point a, ipr::Point b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}
} // namespace uiui::detail
