//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/SegmentedControl/Internal/SegmentLabel.h"

namespace uiui::detail::segmentedControl {
bool SegmentLabel::shouldAnimateProperty(AnimatableProperty property) const {
    return property == AnimatableProperty::Contents || Label::shouldAnimateProperty(property);
}
} // namespace uiui::detail::segmentedControl
