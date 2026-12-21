//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/VisualEffects/VibrancyEffect.h"

namespace uiui {
namespace {

enum class MaterialFamily {
    Thin,
    Regular,
    Chrome,
};

enum class PinnedAppearance {
    Dynamic,
    Light,
    Dark,
};

// Classifies a CoreMaterial BlurEffectStyle (6..20) into its visual style set family and whether the style
// pins Light (11..15) or Dark (16..20).
void classifySystemBlurStyle(
    BlurEffectStyle blurStyle, MaterialFamily &family, PinnedAppearance &appearance
) {
    switch (blurStyle) {
        case BlurEffectStyle::SystemUltraThinMaterial:
        case BlurEffectStyle::SystemThinMaterial:
            family = MaterialFamily::Thin;
            appearance = PinnedAppearance::Dynamic;
            return;
        case BlurEffectStyle::SystemMaterial:
        case BlurEffectStyle::SystemThickMaterial:
            family = MaterialFamily::Regular;
            appearance = PinnedAppearance::Dynamic;
            return;
        case BlurEffectStyle::SystemChromeMaterial:
            family = MaterialFamily::Chrome;
            appearance = PinnedAppearance::Dynamic;
            return;
        case BlurEffectStyle::SystemUltraThinMaterialLight:
        case BlurEffectStyle::SystemThinMaterialLight:
            family = MaterialFamily::Thin;
            appearance = PinnedAppearance::Light;
            return;
        case BlurEffectStyle::SystemMaterialLight:
        case BlurEffectStyle::SystemThickMaterialLight:
            family = MaterialFamily::Regular;
            appearance = PinnedAppearance::Light;
            return;
        case BlurEffectStyle::SystemChromeMaterialLight:
            family = MaterialFamily::Chrome;
            appearance = PinnedAppearance::Light;
            return;
        case BlurEffectStyle::SystemUltraThinMaterialDark:
        case BlurEffectStyle::SystemThinMaterialDark:
            family = MaterialFamily::Thin;
            appearance = PinnedAppearance::Dark;
            return;
        case BlurEffectStyle::SystemMaterialDark:
        case BlurEffectStyle::SystemThickMaterialDark:
            family = MaterialFamily::Regular;
            appearance = PinnedAppearance::Dark;
            return;
        case BlurEffectStyle::SystemChromeMaterialDark:
            family = MaterialFamily::Chrome;
            appearance = PinnedAppearance::Dark;
            return;
        default:
            family = MaterialFamily::Regular;
            appearance = PinnedAppearance::Dynamic;
            return;
    }
}

// Builds a Rec. 709 luminance-and-chroma vibrancy matrix:
// out = luminanceGain * luma + chromaGain * (rgb - luma) + bias.
constexpr ipr::ColorMatrix makeVibrancyMatrix(float luminanceGain, float chromaGain, float bias) {
    constexpr float lumaRed = 0.2126f;
    constexpr float lumaGreen = 0.7152f;
    constexpr float lumaBlue = 0.0722f;
    const float lumaDiff = luminanceGain - chromaGain;
    const float r = lumaDiff * lumaRed;
    const float g = lumaDiff * lumaGreen;
    const float b = lumaDiff * lumaBlue;
    return {
        chromaGain + r, g,              b,              0.0f, bias,
        r,              chromaGain + g, b,              0.0f, bias,
        r,              g,              chromaGain + b, 0.0f, bias,
        0.0f,           0.0f,           0.0f,           1.0f, 0.0f,
    };
}

constexpr ipr::ColorMatrix kLightSecondary = makeVibrancyMatrix(0.50f, 2.00f, 0.044f);
constexpr ipr::ColorMatrix kThinLightSecondary = makeVibrancyMatrix(0.55f, 1.10f, 0.049f);
constexpr ipr::ColorMatrix kLightTertiaryAndSeparator = makeVibrancyMatrix(0.72f, 1.70f, 0.019f);
constexpr ipr::ColorMatrix kThinLightTertiary = makeVibrancyMatrix(0.74f, 1.00f, 0.020f);
constexpr ipr::ColorMatrix kLightQuaternaryAndSecondaryFill = makeVibrancyMatrix(0.85f, 1.40f, 0.000f);
constexpr ipr::ColorMatrix kLightPrimaryFill = makeVibrancyMatrix(0.375f, 2.00f, 0.0625f);
constexpr ipr::ColorMatrix kChromeLightPrimaryFill = makeVibrancyMatrix(0.50f, 1.50f, 0.100f);
constexpr ipr::ColorMatrix kLightTertiaryFill = makeVibrancyMatrix(1.01f, 1.25f, -0.084f);

constexpr ipr::ColorMatrix kDarkSecondary = makeVibrancyMatrix(0.41f, 1.50f, 0.556f);
constexpr ipr::ColorMatrix kThinDarkSecondary = makeVibrancyMatrix(0.425f, 1.00f, 0.538f);
constexpr ipr::ColorMatrix kDarkTertiaryAndSeparator = makeVibrancyMatrix(0.684f, 1.70f, 0.298f);
constexpr ipr::ColorMatrix kThinDarkTertiary = makeVibrancyMatrix(0.665f, 1.20f, 0.318f);
constexpr ipr::ColorMatrix kDarkQuaternaryAndSecondaryFill = makeVibrancyMatrix(0.82f, 1.40f, 0.180f);
constexpr ipr::ColorMatrix kDarkPrimaryFill = makeVibrancyMatrix(0.50f, 1.75f, 0.500f);
constexpr ipr::ColorMatrix kChromeDarkPrimaryFill = makeVibrancyMatrix(0.45f, 0.75f, 0.460f);
constexpr ipr::ColorMatrix kDarkTertiaryFill = makeVibrancyMatrix(0.97f, 1.10f, 0.120f);

ipr::ColorMatrix vibrantMatrixFor(MaterialFamily family, VibrancyEffectStyle style, bool dark) {
    switch (style) {
        case VibrancyEffectStyle::Label:
            return ipr::ColorMatrix{};
        case VibrancyEffectStyle::SecondaryLabel:
            if (family == MaterialFamily::Thin) {
                return dark ? kThinDarkSecondary : kThinLightSecondary;
            }
            return dark ? kDarkSecondary : kLightSecondary;
        case VibrancyEffectStyle::TertiaryLabel:
            if (family == MaterialFamily::Thin) {
                return dark ? kThinDarkTertiary : kThinLightTertiary;
            }
            return dark ? kDarkTertiaryAndSeparator : kLightTertiaryAndSeparator;
        case VibrancyEffectStyle::QuaternaryLabel:
        case VibrancyEffectStyle::SecondaryFill:
            return dark ? kDarkQuaternaryAndSecondaryFill : kLightQuaternaryAndSecondaryFill;
        case VibrancyEffectStyle::Fill:
            if (family == MaterialFamily::Chrome) {
                return dark ? kChromeDarkPrimaryFill : kChromeLightPrimaryFill;
            }
            return dark ? kDarkPrimaryFill : kLightPrimaryFill;
        case VibrancyEffectStyle::TertiaryFill:
            return dark ? kDarkTertiaryFill : kLightTertiaryFill;
        case VibrancyEffectStyle::Separator:
            return dark ? kDarkTertiaryAndSeparator : kLightTertiaryAndSeparator;
    }
    return ipr::ColorMatrix{};
}

} // namespace

std::shared_ptr<VibrancyEffect>
VibrancyEffect::effectForBlurEffect(const std::shared_ptr<const BlurEffect> &blurEffect) {
    if (blurEffect && blurEffect->isSystemMaterial()) {
        return effectForBlurEffect(blurEffect, VibrancyEffectStyle::SecondaryLabel);
    }
    auto effect = std::make_shared<VibrancyEffect>();
    effect->usesVibrantMatrix_ = false;
    effect->tintAlpha_ = 1.0;
    if (blurEffect) {
        effect->blurStyle_ = blurEffect->style();
    }
    return effect;
}

// Ignores `style` when the blur is not a CoreMaterial style; otherwise resolves the CoreMaterial visual
// style set for `(blurStyle, style)`.
std::shared_ptr<VibrancyEffect> VibrancyEffect::effectForBlurEffect(
    const std::shared_ptr<const BlurEffect> &blurEffect, VibrancyEffectStyle style
) {
    if (!blurEffect || !blurEffect->isSystemMaterial()) {
        return effectForBlurEffect(blurEffect);
    }

    auto effect = std::make_shared<VibrancyEffect>();
    effect->blurStyle_ = blurEffect->style();
    effect->style_ = style;

    if (style == VibrancyEffectStyle::Label) {
        // PlatformStrokeLightPrimary / platformStrokeDarkPrimary: no vibrantColorMatrix filter, pure
        // primary stroke tint at alpha = 0.96.
        effect->usesVibrantMatrix_ = false;
        effect->tintAlpha_ = 0.96;
        return effect;
    }

    MaterialFamily family = MaterialFamily::Regular;
    PinnedAppearance appearance = PinnedAppearance::Dynamic;
    classifySystemBlurStyle(*blurEffect->style(), family, appearance);

    const bool useDarkForLight = (appearance == PinnedAppearance::Dark);
    const bool useDarkForDark = (appearance != PinnedAppearance::Light);

    effect->usesVibrantMatrix_ = true;
    effect->tintAlpha_ = 1.0;
    effect->light_.colorMatrix = vibrantMatrixFor(family, style, useDarkForLight);
    effect->dark_.colorMatrix = vibrantMatrixFor(family, style, useDarkForDark);
    return effect;
}

std::shared_ptr<VisualEffect> VibrancyEffect::clone() const {
    return std::make_shared<VibrancyEffect>(*this);
}

} // namespace uiui
