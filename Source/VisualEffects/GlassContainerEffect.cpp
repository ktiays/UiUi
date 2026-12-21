//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/VisualEffects/GlassContainerEffect.h"

namespace uiui {

// UIGlassContainerEffect: smooth-union spacing for grouped child glass.
std::shared_ptr<GlassContainerEffect> GlassContainerEffect::effectWithSpacing(double spacing) {
    auto effect = std::make_shared<GlassContainerEffect>();
    effect->setSpacing(spacing);
    return effect;
}

std::shared_ptr<VisualEffect> GlassContainerEffect::clone() const {
    return std::make_shared<GlassContainerEffect>(*this);
}

} // namespace uiui
