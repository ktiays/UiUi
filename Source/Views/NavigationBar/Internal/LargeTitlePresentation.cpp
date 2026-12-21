//
//  Created by ktiays on 2026/11/11.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/NavigationBar/Internal/LargeTitlePresentation.h"
#include "UiUi/Views/NavigationItem/NavigationItem.h"

namespace uiui::detail::navigationBar {
bool hasSplitViewControllerContextPrimaryColumn(const TraitCollection &traits) {
    return traits.splitViewControllerContext == SplitViewControllerContext::Primary;
}

LargeTitlePresentation largeTitlePresentation(
    const std::vector<std::shared_ptr<NavigationItem>> &items,
    size_t index,
    bool largeTitlesApply,
    bool primaryColumn
) {
    if (index >= items.size() || !items[index]) {
        return LargeTitlePresentation::Inline;
    }
    auto mode = LargeTitleDisplayMode::Automatic;
    for (size_t i = 0; i <= index; ++i) {
        if (items[i] && items[i]->largeTitleDisplayMode() != LargeTitleDisplayMode::Automatic) {
            mode = items[i]->largeTitleDisplayMode();
        }
    }
    const auto always = largeTitlesApply ? LargeTitlePresentation::Large : LargeTitlePresentation::Inline;
    switch (mode) {
        case LargeTitleDisplayMode::Automatic:
            return primaryColumn ? LargeTitlePresentation::Inline : always;
        case LargeTitleDisplayMode::Always:
            return always;
        case LargeTitleDisplayMode::Never:
            return LargeTitlePresentation::Inline;
        case LargeTitleDisplayMode::Inline:
            break;
    }
    const auto &item = *items[index];
    if ((index > 0 && !item.hidesBackButton()) || item.titleView()) {
        return always;
    }
    return largeTitlesApply ? LargeTitlePresentation::InlineLarge : LargeTitlePresentation::Inline;
}

bool rendersInlineLargeTitle(double manualScrollEdgeAppearanceProgress, bool managed) {
    const double backgroundTransitionProgress = managed ? 1 - manualScrollEdgeAppearanceProgress : 0;
    return backgroundTransitionProgress > 0;
}
} // namespace uiui::detail::navigationBar
