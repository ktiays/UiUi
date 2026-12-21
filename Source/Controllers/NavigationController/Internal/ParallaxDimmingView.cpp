//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Controllers/NavigationController/Internal/ParallaxDimmingView.h"
#include <algorithm>

namespace uiui {
std::shared_ptr<ParallaxDimmingView>
ParallaxDimmingView::make(ipr::Rect frame, std::optional<Color> overrideDimmingColor) {
    auto view = std::make_shared<ParallaxDimmingView>(overrideDimmingColor.value_or(Color{0, 0, 0, 0.1f}));
    view->layer()->setName("ParallaxDimmingView");
    view->setFrame(frame);
    view->setBackgroundColor(view->dimmingColor_);
    view->setUserInteractionEnabled(false);
    return view;
}

void ParallaxDimmingView::setBackgroundDimmingAmount(double amount) {
    if (backgroundDimmingAmount_ == amount) {
        return;
    }
    backgroundDimmingAmount_ = amount;
    // The progress spring overshoots; CALayer keeps the opacity within [0, 1] (a live dimming view
    // reads exactly 0 and 1 while the cards overshoot).
    setAlpha(std::clamp(amount, 0.0, 1.0));
}
} // namespace uiui
