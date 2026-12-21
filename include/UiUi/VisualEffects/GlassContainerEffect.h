//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/VisualEffects/VisualEffect.h"
#include <memory>

namespace uiui {

// UIGlassContainerEffect: groups descendant GlassEffect VisualEffectViews into one shared SDF contour with
// smooth union spacing (CASDFLayer.smoothness).
class GlassContainerEffect final : public VisualEffect {
    public:
    GlassContainerEffect() = default;

    static std::shared_ptr<GlassContainerEffect> effectWithSpacing(double spacing = 0.0);

    double spacing() const {
        return spacing_;
    }

    void setSpacing(double spacing) {
        spacing_ = spacing;
    }

    std::shared_ptr<VisualEffect> clone() const override;

    bool operator==(const GlassContainerEffect &) const = default;

    private:
    double spacing_ = 0.0;
};

} // namespace uiui
