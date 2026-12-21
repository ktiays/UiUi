//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Colors/Color.h"
#include "UiUi/VisualEffects/VisualEffect.h"
#include <memory>
#include <optional>

namespace uiui {

enum class GlassEffectStyle : int { Regular = 0, Clear = 1 };

// UIGlassEffect: Liquid Glass material effect for VisualEffectView (and PageControl platters).
class GlassEffect final : public VisualEffect {
    public:
    static std::shared_ptr<GlassEffect> effectWithStyle(GlassEffectStyle style);

    GlassEffectStyle style() const {
        return style_;
    }

    bool isInteractive() const {
        return interactive_;
    }

    void setInteractive(bool interactive) {
        interactive_ = interactive;
    }

    const std::optional<Color> &tintColor() const {
        return tintColor_;
    }

    void setTintColor(std::optional<Color> color) {
        tintColor_ = std::move(color);
    }

    std::shared_ptr<VisualEffect> clone() const override;

    bool operator==(const GlassEffect &) const = default;

    private:
    explicit GlassEffect(GlassEffectStyle style) : style_(style) {}

    GlassEffectStyle style_ = GlassEffectStyle::Regular;
    bool interactive_ = false;
    std::optional<Color> tintColor_;
};

} // namespace uiui
