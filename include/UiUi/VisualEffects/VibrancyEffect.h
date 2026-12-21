//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/ColorMatrix.h"
#include "UiUi/Traits/TraitCollection.h"
#include "UiUi/VisualEffects/BlurEffect.h"
#include "UiUi/VisualEffects/VisualEffect.h"
#include <algorithm>
#include <memory>
#include <optional>

namespace uiui {

// The inputs of one vibrantColorMatrix filter.
struct VibrantColorMatrixConfiguration {
    ipr::ColorMatrix colorMatrix;
    // inputClamp: the largest straight color component; zero leaves the color unlimited.
    double maxColorComponent = 0;
    // inputClampPreserveHue.
    bool preservesHue = false;

    bool operator==(const VibrantColorMatrixConfiguration &) const = default;
};

// UIVibrancyEffectStyle, verified in _lookupVibrancyEffectDescription.
enum class VibrancyEffectStyle : int {
    Label = 0,
    SecondaryLabel = 1,
    TertiaryLabel = 2,
    QuaternaryLabel = 3,
    Fill = 4,
    SecondaryFill = 5,
    TertiaryFill = 6,
    Separator = 7
};

class VibrancyEffect final : public VisualEffect {
    public:
    VibrancyEffect() = default;

    static VibrancyEffect
    vibrantEffect(VibrantColorMatrixConfiguration light, VibrantColorMatrixConfiguration dark, double alpha) {
        VibrancyEffect effect;
        effect.light_ = light;
        effect.dark_ = dark;
        effect.tintAlpha_ = std::clamp(alpha, 0.0, 1.0);
        return effect;
    }

    // Defaults to SecondaryLabel (1) for CoreMaterial blur styles (6..20).
    static std::shared_ptr<VibrancyEffect>
    effectForBlurEffect(const std::shared_ptr<const BlurEffect> &blurEffect);

    static std::shared_ptr<VibrancyEffect>
    effectForBlurEffect(const std::shared_ptr<const BlurEffect> &blurEffect, VibrancyEffectStyle style);

    // The dark configuration in the dark appearance, else the light one.
    const VibrantColorMatrixConfiguration &configuration(const TraitCollection &traits) const {
        return traits.userInterfaceStyle == UserInterfaceStyle::Dark ? dark_ : light_;
    }

    const VibrantColorMatrixConfiguration &lightConfiguration() const {
        return light_;
    }

    const VibrantColorMatrixConfiguration &darkConfiguration() const {
        return dark_;
    }

    // The alpha of the white tint color the content draws in.
    double tintAlpha() const {
        return tintAlpha_;
    }

    std::optional<BlurEffectStyle> blurStyle() const {
        return blurStyle_;
    }

    std::optional<VibrancyEffectStyle> style() const {
        return style_;
    }

    // True when the vibrancy effect applies a vibrantColorMatrix filter (styles 1..7 and direct
    // vibrantEffect instances); false when it applies pure tinting without a filter (Label = 0 and
    // classic fallback).
    bool usesVibrantMatrix() const {
        return usesVibrantMatrix_;
    }

    std::shared_ptr<VisualEffect> clone() const override;

    bool operator==(const VibrancyEffect &other) const {
        return light_ == other.light_ && dark_ == other.dark_ && tintAlpha_ == other.tintAlpha_ &&
               blurStyle_ == other.blurStyle_ && style_ == other.style_ &&
               usesVibrantMatrix_ == other.usesVibrantMatrix_;
    }

    private:
    VibrantColorMatrixConfiguration light_;
    VibrantColorMatrixConfiguration dark_;
    double tintAlpha_ = 1;
    std::optional<BlurEffectStyle> blurStyle_;
    std::optional<VibrancyEffectStyle> style_;
    bool usesVibrantMatrix_ = true;
};

} // namespace uiui
