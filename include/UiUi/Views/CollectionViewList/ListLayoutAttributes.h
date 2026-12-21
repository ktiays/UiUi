//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Colors/Color.h"
#include "UiUi/Views/View/CornerMask.h"
#include "UiUi/Views/View/EdgeInsets.h"
#include <optional>

namespace uiui {
// The appearance of a list, as UICollectionLayoutListAppearance.
enum class CollectionLayoutListAppearance { Plain, Grouped, InsetGrouped, Sidebar, SidebarPlain };

// What a list section adds to an element's layout attributes: the list's appearance, which corners the
// cell's background rounds and by how much, whether a cell is styled as the section header, and the colors
// of the list's background and separator decorations.
struct ListLayoutAttributes {
    CollectionLayoutListAppearance appearance = CollectionLayoutListAppearance::Plain;
    CornerMask maskedCorners = CornerMask::None;
    double cornerRadius = 0;
    bool styledAsHeader = false;
    bool styledAsFooter = false;
    // The layout margins the list gives the element (_defaultDirectionalLayoutMargins).
    DirectionalEdgeInsets layoutMargins;
    // The separator insets a list cell prefers in its preferred attributes: from its edges to its
    // text and to its trailing margin (_separatorInsetsFromPrimaryTextLayoutFrameWithDefaultInsets:).
    std::optional<DirectionalEdgeInsets> preferredSeparatorInsets;
    Color separatorColor = Color::separator();
    // The list's background, for its background decoration.
    Color backgroundColor = Color::systemBackground();

    bool operator==(const ListLayoutAttributes &) const = default;
};
} // namespace uiui
