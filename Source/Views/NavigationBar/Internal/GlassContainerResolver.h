//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include <map>
#include <limits>
#include <optional>

namespace uiui::detail::navigationBar {
// Geometric relationship between a candidate platter/item shape and a target shape.
struct GeometryResult {
    // The distance between the shapes: the per-axis gaps, 0 where they overlap, rounded to the pixel.
    double distance = 0;
    // Disjoint, or overlapping by less than half the smaller area.
    bool loose = false;
    // The target's centre minus the candidate's centre, when the shapes are disjoint.
    std::optional<ipr::Point> offset;
};

GeometryResult geometryResult(const ipr::Rect &candidate, const ipr::Rect &target, double pixelScale);

// Whether a loose candidate at least three times the other shape's area and no smaller than it is
// excluded from matching.
bool isUnmatchable(const GeometryResult &result, const ipr::Rect &candidate, const ipr::Rect &target);

template <typename Key>
bool hasCloseElement(
    const ipr::Rect &potentialSource,
    const Key &target,
    const ipr::Rect &targetFrame,
    double closestDistance,
    const std::map<Key, ipr::Rect> &elements,
    double maxDistance,
    double pixelScale
) {
    std::optional<ipr::Rect> closestElement;
    for (const auto &[key, frame] : elements) {
        if (key == target) {
            continue;
        }
        if (geometryResult(frame, targetFrame, pixelScale).distance > maxDistance) {
            continue;
        }
        const auto result = geometryResult(potentialSource, frame, pixelScale);
        if (result.distance < closestDistance && !isUnmatchable(result, frame, potentialSource)) {
            closestDistance = result.distance;
            closestElement = frame;
        }
    }
    if (!closestElement) {
        return false;
    }
    const auto bridge = geometryResult(potentialSource, *closestElement, pixelScale);
    return bridge.distance <= maxDistance && !isUnmatchable(bridge, *closestElement, potentialSource);
}

// Finds the nearest matchable source candidate for a target element (platter or bar item).
// Candidates beyond `maxDistance` only match when `hasCloseElement` finds a bridging element in
// `otherElements`.
template <typename Key>
std::optional<Key> sourceElement(
    const Key &target,
    const ipr::Rect &targetFrame,
    const std::map<Key, ipr::Rect> &candidates,
    const std::map<Key, ipr::Rect> &otherElements,
    double maxDistance,
    double pixelScale
) {
    std::optional<Key> best;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (const auto &[key, frame] : candidates) {
        const auto result = geometryResult(frame, targetFrame, pixelScale);
        if (isUnmatchable(result, frame, targetFrame)) {
            continue;
        }
        if (result.distance < bestDistance) {
            bestDistance = result.distance;
            best = key;
        }
    }
    if (!best || bestDistance <= maxDistance) {
        return best;
    }
    return hasCloseElement(
               candidates.at(*best), target, targetFrame, bestDistance, otherElements, maxDistance, pixelScale
           )
               ? best
               : std::nullopt;
}

// The unit point a source's pulse scales about.
ipr::Point transitionAnchor(const ipr::Rect &source, ipr::Size containerSize);

// The delay before a matched entry starts to move. `sourceChanges` is whether the source itself
// takes part in the change: inserted, for a removed entry; removed, for an inserted one.
std::optional<double> resolvedScheduledDelay(
    const GeometryResult &sourceResult, bool isRemoval, bool sourceChanges, ipr::Size containerSize
);
} // namespace uiui::detail::navigationBar
