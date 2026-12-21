//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/VisualEffects/VisualEffect.h"
#include <memory>
#include <optional>

namespace uiui {

enum class BlurEffectStyle : int {
    ExtraLight = 0,
    Light = 1,
    Dark = 2,
    ExtraDark = 3,
    Regular = 4,
    Prominent = 5,
    SystemUltraThinMaterial = 6,
    SystemThinMaterial = 7,
    SystemMaterial = 8,
    SystemThickMaterial = 9,
    SystemChromeMaterial = 10,
    SystemUltraThinMaterialLight = 11,
    SystemThinMaterialLight = 12,
    SystemMaterialLight = 13,
    SystemThickMaterialLight = 14,
    SystemChromeMaterialLight = 15,
    SystemUltraThinMaterialDark = 16,
    SystemThinMaterialDark = 17,
    SystemMaterialDark = 18,
    SystemThickMaterialDark = 19,
    SystemChromeMaterialDark = 20
};

// UIBlurEffect: classic backdrop blur + tint settings (0..5), CoreMaterial system materials (6..20), or a
// custom-radius Gaussian blur.
class BlurEffect final : public VisualEffect {
    public:
    static std::shared_ptr<BlurEffect> effectWithStyle(BlurEffectStyle style);

    static std::shared_ptr<BlurEffect> effectWithBlurRadius(double blurRadius, double scale = 0.0);

    std::optional<BlurEffectStyle> style() const {
        return style_;
    }

    std::optional<double> customBlurRadius() const {
        return customBlurRadius_;
    }

    double customScale() const {
        return customScale_;
    }

    bool isSystemMaterial() const;

    std::shared_ptr<VisualEffect> clone() const override;

    bool operator==(const BlurEffect &) const = default;

    private:
    explicit BlurEffect(BlurEffectStyle style) : style_(style) {}

    BlurEffect(double blurRadius, double scale) : customBlurRadius_(blurRadius), customScale_(scale) {}

    std::optional<BlurEffectStyle> style_;
    std::optional<double> customBlurRadius_;
    double customScale_ = 0.0;
};

} // namespace uiui
