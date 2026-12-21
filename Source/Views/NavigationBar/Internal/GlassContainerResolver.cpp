//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/NavigationBar/Internal/GlassContainerResolver.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui::detail::navigationBar {
namespace {
double area(const ipr::Rect &rect) {
    return std::max(0.0, rect.size.width) * std::max(0.0, rect.size.height);
}

ipr::Point midpoint(const ipr::Rect &rect) {
    return {rect.origin.x + rect.size.width / 2, rect.origin.y + rect.size.height / 2};
}
} // namespace

// Computes the distance between two shapes as the length of their per-axis edge gaps (0 where overlapping),
// rounded to pixels. Disjoint shapes record the center-to-center offset; overlapping shapes are marked
// loose when their intersection is less than half the smaller area.
GeometryResult geometryResult(const ipr::Rect &candidate, const ipr::Rect &target, double pixelScale) {
    const double dx = std::max(
        0.0,
        std::max(
            candidate.origin.x - (target.origin.x + target.size.width),
            target.origin.x - (candidate.origin.x + candidate.size.width)
        )
    );
    const double dy = std::max(
        0.0,
        std::max(
            candidate.origin.y - (target.origin.y + target.size.height),
            target.origin.y - (candidate.origin.y + candidate.size.height)
        )
    );
    const double distance = std::hypot(dx, dy);
    const double width =
        std::min(candidate.origin.x + candidate.size.width, target.origin.x + target.size.width) -
        std::max(candidate.origin.x, target.origin.x);
    const double height =
        std::min(candidate.origin.y + candidate.size.height, target.origin.y + target.size.height) -
        std::max(candidate.origin.y, target.origin.y);
    GeometryResult result;
    result.distance = pixelScale > 0 ? std::round(distance * pixelScale) / pixelScale : distance;
    if (width > 0 && height > 0) {
        result.loose = width * height < 0.5 * std::min(area(candidate), area(target));
    } else {
        result.loose = true;
        const auto from = midpoint(candidate);
        const auto to = midpoint(target);
        result.offset = ipr::Point{to.x - from.x, to.y - from.y};
    }
    return result;
}

// SourceElement and hasCloseElement skip a loose candidate at least three times the other shape's area and
// no smaller than it.
bool isUnmatchable(const GeometryResult &result, const ipr::Rect &candidate, const ipr::Rect &target) {
    const double larger = std::max(area(candidate), area(target));
    const double smaller = std::min(area(candidate), area(target));
    return result.loose && smaller > 0 && larger / smaller >= 3 && area(candidate) >= area(target);
}

// Computes the unit anchor point for scaling a source shape: per axis, 0 if its center precedes the
// container's center, 1 if it follows, and 0.5 at the center (or for empty geometry).
ipr::Point transitionAnchor(const ipr::Rect &source, ipr::Size containerSize) {
    if (area(source) <= 0 || containerSize.width <= 0 || containerSize.height <= 0) {
        return {0.5, 0.5};
    }
    const auto centre = midpoint(source);
    const auto axis = [](double value, double length) {
        if (value == length / 2) {
            return 0.5;
        }
        return value < length / 2 ? 0.0 : 1.0;
    };
    return {axis(centre.x, containerSize.width), axis(centre.y, containerSize.height)};
}

// Computes the scheduled delay before a matched entry begins moving. Only disjoint shapes carry an offset:
// a removed entry waits only when its source is inserted (by minDelay), and an inserted entry waits unless
// its source is removed by minDelay + min(maxDelay, delayFactor * |offset| / |containerSize|).
std::optional<double> resolvedScheduledDelay(
    const GeometryResult &sourceResult, bool isRemoval, bool sourceChanges, ipr::Size containerSize
) {
    constexpr double delayFactor = 0.33;
    constexpr double minDelay = 0.083;
    constexpr double maxDelay = 0.166;
    if (!sourceResult.offset) {
        return std::nullopt;
    }
    if (isRemoval) {
        return sourceChanges ? std::optional<double>(minDelay) : std::nullopt;
    }
    if (sourceChanges) {
        return std::nullopt;
    }
    const double container = std::hypot(containerSize.width, containerSize.height);
    const double offset = std::hypot(sourceResult.offset->x, sourceResult.offset->y);
    const double scaled = container > 0 ? delayFactor * offset / container : 0;
    return minDelay + std::min(maxDelay, scaled);
}
} // namespace uiui::detail::navigationBar
