//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutItem.h"
#include "UiUi/Views/View/Axis.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace uiui::detail::compositionalLayout {

// The perpendicular axis of a single axis.
inline Axis orthogonal(Axis axis) {
    return axis == Axis::Horizontal ? Axis::Vertical : Axis::Horizontal;
}

inline double &component(ipr::Size &size, Axis axis) {
    return axis == Axis::Horizontal ? size.width : size.height;
}

inline double component(const ipr::Size &size, Axis axis) {
    return axis == Axis::Horizontal ? size.width : size.height;
}

inline double &component(ipr::Point &point, Axis axis) {
    return axis == Axis::Horizontal ? point.x : point.y;
}

inline double component(const ipr::Point &point, Axis axis) {
    return axis == Axis::Horizontal ? point.x : point.y;
}

struct FrameResult {
    enum class Kind { Item, Supplementary, Decoration };

    ipr::Rect frame;
    Kind kind = Kind::Item;
    // Items: the leaf index within the solution. Item-level supplementaries: the owning item's index.
    // Boundary supplementaries: the index among items of the kind.
    size_t index = 0;
    std::string elementKind;
    long zIndex = 0;
    bool estimatedWidth = false;
    bool estimatedHeight = false;
};

// Frames relative to the solution's origin, the number of leaf items, and the resolved size.
struct ItemSolution {
    std::vector<FrameResult> frames;
    size_t itemFrameCount = 0;
    ipr::Size layoutSize;
    ipr::Rect fittingFrame;
    std::string error;
};

// Measured sizes of leaf items, by index relative to the first item of the solution.
using PreferredSizes = std::function<std::optional<ipr::Size>(size_t)>;

struct SolveParameters {
    Axis sectionAxis = Axis::Vertical;
    double displayScale = 1;
    TraitCollection traits;
    PreferredSizes preferredSizes;
    ipr::Size largestKnownItemSize;
};

// NSCollectionLayoutSize _effectiveSizeForContainer:displayScale:ignoringInsets:: fractional dimensions
// are floored to the pixel.
ipr::Size effectiveSize(
    const CollectionLayoutSize &size,
    const CollectionLayoutContainer &container,
    double displayScale,
    bool ignoringInsets = false
);

// The container axes the size depends on: Horizontal for a dimension relative to the container
// width, Vertical for one relative to its height.
Axis containerSizeDependentAxes(const CollectionLayoutSize &size);

bool containsEstimatedDimension(const CollectionLayoutItem &item);

ItemSolution solveItem(
    const CollectionLayoutItem &item,
    const CollectionLayoutContainer &container,
    const SolveParameters &parameters,
    size_t maxFrameCount,
    size_t depth
);

} // namespace uiui::detail::compositionalLayout
