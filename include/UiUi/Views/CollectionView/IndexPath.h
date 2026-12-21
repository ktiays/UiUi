//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <compare>
#include <cstddef>
#include <functional>
#include <limits>

namespace uiui {

// The two-level position of an element in a collection view, NSIndexPath's section and item
// (UIKit's `indexPathForItem:inSection:`). Index paths order by section, then by item.
struct IndexPath {
    // NSNotFound. A section-level update item uses it as its item, and a layout-wide supplementary
    // element (NSIndexPath of length one) uses it as its item.
    static constexpr size_t NotFound = std::numeric_limits<size_t>::max();

    size_t section = 0;
    size_t item = 0;

    static IndexPath forItem(size_t item, size_t section) {
        return {section, item};
    }

    auto operator<=>(const IndexPath &) const = default;
};

} // namespace uiui

template <> struct std::hash<uiui::IndexPath> {
    size_t operator()(const uiui::IndexPath &indexPath) const noexcept {
        return std::hash<size_t>()(indexPath.section) * 1000003u ^ std::hash<size_t>()(indexPath.item);
    }
};
