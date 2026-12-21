//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/Label/Label.h"

namespace uiui::detail::segmentedControl {
// UISegmentLabel: a segment's title. Unlike a plain label it animates its contents, so a font or
// color change inside the selection animation crossfades the old and the new image.
class SegmentLabel final : public Label {
    protected:
    // `contents`, and otherwise what a view animates.
    bool shouldAnimateProperty(AnimatableProperty property) const override;
};
} // namespace uiui::detail::segmentedControl
