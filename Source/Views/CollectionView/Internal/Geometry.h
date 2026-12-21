//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include <algorithm>
#include <cmath>
#include <optional>

// Rectangle arithmetic with Core Graphics semantics used by collection view layout decisions: rectangles
// that only touch do not intersect, a zero-size rectangle strictly inside another intersects it, and a
// point on the maximum edge is outside.
namespace uiui::detail::collectionView::geometry {

inline double minX(const ipr::Rect &rect) {
    return rect.origin.x;
}

inline double minY(const ipr::Rect &rect) {
    return rect.origin.y;
}

inline double maxX(const ipr::Rect &rect) {
    return rect.origin.x + rect.size.width;
}

inline double maxY(const ipr::Rect &rect) {
    return rect.origin.y + rect.size.height;
}

inline double midX(const ipr::Rect &rect) {
    return rect.origin.x + rect.size.width * 0.5;
}

inline double midY(const ipr::Rect &rect) {
    return rect.origin.y + rect.size.height * 0.5;
}

inline bool isEmpty(const ipr::Rect &rect) {
    return rect.size.width <= 0 || rect.size.height <= 0;
}

inline bool isFinite(const ipr::Rect &rect) {
    return std::isfinite(rect.origin.x) && std::isfinite(rect.origin.y) && std::isfinite(rect.size.width) &&
           std::isfinite(rect.size.height);
}

// CGRectIntersectsRect.
inline bool intersects(const ipr::Rect &a, const ipr::Rect &b) {
    return minX(a) < maxX(b) && minX(b) < maxX(a) && minY(a) < maxY(b) && minY(b) < maxY(a);
}

// CGRectIntersection; nullopt is CGRectNull.
inline std::optional<ipr::Rect> intersection(const ipr::Rect &a, const ipr::Rect &b) {
    const double x1 = std::max(minX(a), minX(b));
    const double x2 = std::min(maxX(a), maxX(b));
    const double y1 = std::max(minY(a), minY(b));
    const double y2 = std::min(maxY(a), maxY(b));
    if (x2 < x1 || y2 < y1) {
        return std::nullopt;
    }
    return ipr::Rect{x1, y1, x2 - x1, y2 - y1};
}

// CGRectUnion of two non-null rectangles.
inline ipr::Rect unionRect(const ipr::Rect &a, const ipr::Rect &b) {
    const double x1 = std::min(minX(a), minX(b));
    const double y1 = std::min(minY(a), minY(b));
    return {x1, y1, std::max(maxX(a), maxX(b)) - x1, std::max(maxY(a), maxY(b)) - y1};
}

// CGRectContainsRect.
inline bool contains(const ipr::Rect &a, const ipr::Rect &b) {
    return minX(b) >= minX(a) && minY(b) >= minY(a) && maxX(b) <= maxX(a) && maxY(b) <= maxY(a);
}

// CGRectContainsPoint.
inline bool contains(const ipr::Rect &rect, ipr::Point point) {
    return point.x >= minX(rect) && point.x < maxX(rect) && point.y >= minY(rect) && point.y < maxY(rect);
}

inline ipr::Rect offset(const ipr::Rect &rect, double dx, double dy) {
    return {rect.origin.x + dx, rect.origin.y + dy, rect.size.width, rect.size.height};
}

inline ipr::Rect inset(const ipr::Rect &rect, double top, double left, double bottom, double right) {
    return {
        rect.origin.x + left,
        rect.origin.y + top,
        std::max(0.0, rect.size.width - left - right),
        std::max(0.0, rect.size.height - top - bottom),
    };
}

// UIKit's pixel rounding: round(value * scale) / scale.
inline double roundToScale(double value, double scale) {
    if (scale <= 0 || scale == 1) {
        return std::round(value);
    }
    return std::round(value * scale) / scale;
}

inline double floorToScale(double value, double scale) {
    if (scale <= 0 || scale == 1) {
        return std::floor(value);
    }
    return std::floor(value * scale) / scale;
}

} // namespace uiui::detail::collectionView::geometry
