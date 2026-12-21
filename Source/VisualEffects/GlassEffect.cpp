//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/VisualEffects/GlassEffect.h"

namespace uiui {

std::shared_ptr<GlassEffect> GlassEffect::effectWithStyle(GlassEffectStyle style) {
    return std::shared_ptr<GlassEffect>(new GlassEffect(style));
}

std::shared_ptr<VisualEffect> GlassEffect::clone() const {
    return std::shared_ptr<GlassEffect>(new GlassEffect(*this));
}

} // namespace uiui
