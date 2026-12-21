//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/ScrollView/ScrollEdgeEffect.h"
#include "UiUi/Views/ScrollView/ScrollView.h"

namespace uiui {
void ScrollEdgeEffect::setStyle(ScrollEdgeEffectStyle style) {
    if (style == style_) {
        return;
    }
    style_ = style;
    owner_.updateTopEdgeEffect();
}

void ScrollEdgeEffect::setHidden(bool hidden) {
    if (hidden == hidden_) {
        return;
    }
    hidden_ = hidden;
    owner_.updateTopEdgeEffect();
}
} // namespace uiui
