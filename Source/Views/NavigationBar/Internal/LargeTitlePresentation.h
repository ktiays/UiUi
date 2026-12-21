//
//  Created by ktiays on 2026/11/11.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <cstddef>
#include <memory>
#include "UiUi/Traits/TraitCollection.h"
#include <vector>

namespace uiui {
class NavigationItem;
}

namespace uiui::detail::navigationBar {
// How an item of a navigation stack shows its title, as the visual provider's display mode answer: in the
// bar's row only, with a large title below the row, or as a large title drawn in the row (an inline large
// title, answer 2).
enum class LargeTitlePresentation { Inline, Large, InlineLarge };

bool hasSplitViewControllerContextPrimaryColumn(const TraitCollection &traits);

LargeTitlePresentation largeTitlePresentation(
    const std::vector<std::shared_ptr<NavigationItem>> &items,
    size_t index,
    bool largeTitlesApply,
    bool primaryColumn = false
);

bool rendersInlineLargeTitle(double manualScrollEdgeAppearanceProgress, bool managed);
} // namespace uiui::detail::navigationBar
