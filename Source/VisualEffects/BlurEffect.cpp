//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/VisualEffects/BlurEffect.h"
#include <algorithm>
#include <cmath>

namespace uiui {

std::shared_ptr<BlurEffect> BlurEffect::effectWithStyle(BlurEffectStyle style) {
    return std::shared_ptr<BlurEffect>(new BlurEffect(style));
}

std::shared_ptr<BlurEffect> BlurEffect::effectWithBlurRadius(double blurRadius, double scale) {
    const double sanitizedRadius = std::isfinite(blurRadius) ? std::max(0.0, blurRadius) : 0.0;
    const double sanitizedScale = std::isfinite(scale) ? std::max(0.0, scale) : 0.0;
    return std::shared_ptr<BlurEffect>(new BlurEffect(sanitizedRadius, sanitizedScale));
}

// Styles 6..20 resolve through CoreMaterial recipes.
bool BlurEffect::isSystemMaterial() const {
    if (!style_) {
        return false;
    }
    const int value = static_cast<int>(*style_);
    return value >= static_cast<int>(BlurEffectStyle::SystemUltraThinMaterial) &&
           value <= static_cast<int>(BlurEffectStyle::SystemChromeMaterialDark);
}

std::shared_ptr<VisualEffect> BlurEffect::clone() const {
    return std::shared_ptr<BlurEffect>(new BlurEffect(*this));
}

} // namespace uiui
