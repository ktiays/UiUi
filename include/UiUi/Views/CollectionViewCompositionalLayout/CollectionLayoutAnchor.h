//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include <optional>

namespace uiui {

// NSDirectionalRectEdge.
enum class DirectionalRectEdge : unsigned {
    None = 0,
    Top = 1,
    Leading = 2,
    Bottom = 4,
    Trailing = 8,
    All = 15
};

constexpr DirectionalRectEdge operator|(DirectionalRectEdge a, DirectionalRectEdge b) {
    return static_cast<DirectionalRectEdge>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

constexpr bool contains(DirectionalRectEdge set, DirectionalRectEdge edge) {
    return (static_cast<unsigned>(set) & static_cast<unsigned>(edge)) != 0;
}

// NSRectAlignment.
enum class RectAlignment {
    None,
    Top,
    TopLeading,
    Leading,
    BottomLeading,
    Bottom,
    BottomTrailing,
    Trailing,
    TopTrailing
};

// The space around one item, NSCollectionLayoutSpacing. A flexible spacing is a minimum that grows
// to share the space left in its group.
struct CollectionLayoutSpacing {
    double spacing = 0;
    bool isFlexible = false;

    static CollectionLayoutSpacing fixed(double spacing) {
        return {spacing, false};
    }

    static CollectionLayoutSpacing flexible(double spacing) {
        return {spacing, true};
    }

    bool operator==(const CollectionLayoutSpacing &) const = default;
};

// Space outside an item on each edge, NSCollectionLayoutEdgeSpacing.
struct CollectionLayoutEdgeSpacing {
    std::optional<CollectionLayoutSpacing> leading;
    std::optional<CollectionLayoutSpacing> top;
    std::optional<CollectionLayoutSpacing> trailing;
    std::optional<CollectionLayoutSpacing> bottom;

    bool operator==(const CollectionLayoutEdgeSpacing &) const = default;
};

// Where a supplementary item attaches to its container, NSCollectionLayoutAnchor. Without an item
// anchor the item sits inside the container's edge or corner; an absolute offset moves it in points,
// a fractional offset in multiples of the item's own size.
class CollectionLayoutAnchor {
    public:
    static CollectionLayoutAnchor withEdges(DirectionalRectEdge edges) {
        return {edges, {}, false};
    }

    static CollectionLayoutAnchor withEdges(DirectionalRectEdge edges, ipr::Point absoluteOffset) {
        return {edges, absoluteOffset, false};
    }

    static CollectionLayoutAnchor
    withEdgesFractionalOffset(DirectionalRectEdge edges, ipr::Point fractionalOffset) {
        return {edges, fractionalOffset, true};
    }

    DirectionalRectEdge edges() const {
        return edges_;
    }

    ipr::Point offset() const {
        return offset_;
    }

    bool isAbsoluteOffset() const {
        return !offsetIsUnit_;
    }

    bool isFractionalOffset() const {
        return offsetIsUnit_;
    }

    // The unit point of the container the edges select.
    ipr::Point anchorPoint() const;

    ipr::Rect itemFrame(
        ipr::Rect containerRect, ipr::Size itemSize, const std::optional<CollectionLayoutAnchor> &itemAnchor
    ) const;

    bool operator==(const CollectionLayoutAnchor &) const = default;

    private:
    CollectionLayoutAnchor(DirectionalRectEdge edges, ipr::Point offset, bool offsetIsUnit)
        : edges_(edges), offset_(offset), offsetIsUnit_(offsetIsUnit) {}

    DirectionalRectEdge edges_;
    ipr::Point offset_;
    bool offsetIsUnit_;
};

} // namespace uiui
