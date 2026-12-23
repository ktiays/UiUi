//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include "Source/Application/Internal/GlobalState.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>

namespace uiui::detail::glass {
namespace {
constexpr double pi = std::numbers::pi;

double lerp(double a, double b, double t) {
    return a + (b - a) * t;
}

double shorterSide(ipr::Size size) {
    return std::max(0.0, std::min(size.width, size.height));
}

// The key and fill highlight spread: 80 degrees up to 96 points, 90 degrees from 192 points,
// shared across regular glass and both lens configurations.
double highlightSpread(double m) {
    return lerp(80 * pi / 180, pi / 2, std::clamp((m - 96) / 96, 0.0, 1.0));
}

// The middle of the tint amount, at which the recipes have their standard values.
constexpr double standardTintAmount = 0.5;

// A parameter that follows the tint amount in two straight lines: `clear` at 0, `standard` at 0.5, `tinted`
// at 1.
double tinting(double clear, double standard, double tinted, double tintAmount) {
    const double end = tintAmount < standardTintAmount ? clear : tinted;
    return standard + (end - standard) * std::abs(2 * tintAmount - 1);
}

// Regular glass recipe interpolated between small (<= 64 pt) and large (>= 160 pt) sizes.
ResolvedGlass resolveRegular(ipr::Size size, bool dark, double tintAmount) {
    const double m = shorterSide(size);
    const double t = std::clamp((m - 64) / 96, 0.0, 1.0);
    ResolvedGlass result;
    result.backdropScale = {GlassBackdropScale::Kind::Perceptual, 0};
    result.innerRefractionAmount = -std::min(m / 2, 60.0);
    result.innerRefractionHeight = std::min(m / 4, 20.0);
    result.outerRefractionAmount = std::max(16.0, m / 4);
    result.outerRefractionHeight = std::max(16.0, m / 5);
    result.outerRefractionDistance = -1;
    result.outerRefractionOpacity = 0.6;
    result.blurRadius = 5;
    result.blurDistance = -m / 2;
    result.blurDistance1 = -1;
    result.blurOpacity0 = 0.8 * t;
    result.blurOpacity1 = 0.4 * t;
    result.blurOpacity2 = 0.5;
    result.blurOpacity3 = 1;
    result.blurFillRadius = 8;
    const double blurFillBlendOpacity = tinting(0.675, 0.9, 0.9, tintAmount);
    result.blurFillDarkenOpacity = dark ? blurFillBlendOpacity : 0;
    result.blurFillLightenOpacity = dark ? 0 : blurFillBlendOpacity;
    result.blurFillNormalOpacity = tintAmount;
    result.faceWhite = dark ? 1.125 : 1.03;
    result.faceBlack = dark ? 0.125 : 0.4;
    result.faceSaturation = dark ? 1.3 : 1.2;
    // Light: 20% white, from none when clear to 50% when tinted. Dark: transparent black, to 50% of a dark
    // gray when tinted.
    result.faceFillOpacity = dark ? tinting(0, 0, 0.5, tintAmount) : tinting(0, 0.2, 0.5, tintAmount);
    result.faceFillWhite = dark ? tinting(0.125, 0, 0.125, tintAmount) : 1;
    result.faceOpacity = 1;
    // Light: 0.94 at every size. Dark: 0.6 for the small preset, falling to 0.35 (0.45 when clear), which
    // it reaches at 104 points (0.55 at 72, 0.45 at 88, 0.375 at 100).
    result.faceMaxLuminance =
        dark ? lerp(0.6, tinting(0.45, 0.35, 0.35, tintAmount), std::clamp((m - 64) / 40, 0.0, 1.0)) : 0.94;
    result.bleed = 0.35 * m;
    result.bleedBlurRadius = t > 0 ? std::min(0.35 * m, 160.0) : 0;
    result.bleedOpacity = (dark ? 0.8 : 0.5) * t;
    result.gradientOvalization = result.bleedOpacity > 0 ? 0.5 : 0;
    result.bleedDistance = 1;
    result.bleedWhite = dark ? 0.5 : 1;
    result.bleedBlack = dark ? 0.125 : 0.9;
    result.bleedSaturation = dark ? 1 : 1.2;
    result.bleedDarkenBlend = !dark;
    result.ringShadowWidth = 4;
    result.ringShadowBlurRadius = 5;
    result.ringShadowOffset = 8;
    result.ringShadowOpacity = 0.06;
    result.ringShadowMask = 1;
    result.shadowOpacity = lerp(0.04, dark ? 0.6 : 0.4, t);
    result.shadowRadius = lerp(4, 24, t);
    result.shadowOffset = 8;
    result.lightingAmount = 0.4;
    result.lightingHeight = 8.0 / 15.0;
    result.lightingSpread = dark ? 5.0 * pi / 12.0 : 106.0 * pi / 180.0;
    result.highlightSpread = highlightSpread(m);
    return result;
}

// Clear glass recipe: lighter blur and stronger refraction with no bleed or drop shadow, and a blur fill only
// above the middle of the tint amount.
ResolvedGlass resolveClear(ipr::Size size, double tintAmount) {
    const double m = shorterSide(size);
    ResolvedGlass result;
    result.backdropScale = {GlassBackdropScale::Kind::Fixed, 0.5};
    result.shadowColor = {0, 0, 0, 0.1f};
    result.ringShadowMask = 0;
    result.innerRefractionAmount = -std::min(0.65 * m, 60.0);
    result.innerRefractionHeight = std::min(0.36 * m, 20.0);
    result.outerRefractionAmount = 0.2 * m;
    result.outerRefractionHeight = 0.125 * m;
    result.outerRefractionDistance = -1;
    result.blurRadius = tinting(0, 0.75, 0.75, tintAmount);
    result.blurDistance = -m / 2;
    result.blurDistance1 = -1;
    result.blurOpacity0 = 1;
    result.blurOpacity1 = 0.5;
    result.blurOpacity2 = 0.5;
    result.blurOpacity3 = 1;
    if (tintAmount > standardTintAmount) {
        result.blurFillRadius = 8;
        result.blurFillNormalOpacity = tinting(0, 0, 1, tintAmount);
        result.minimumBackdropMargin = 16;
    }
    result.faceWhite = 1.08;
    result.faceBlack = 0.125;
    result.faceSaturation = 1.06;
    result.faceOpacity = 1;
    result.bleedDistance = 1;
    result.bleedBlack = 0.75;
    result.bleedSaturation = 1.2;
    result.shadowOffset = 8;
    result.lightingAmount = 0.4;
    result.lightingHeight = 8.0 / 15.0;
    result.lightingSpread = 5.0 * pi / 12.0;
    result.highlightSpread = highlightSpread(m);
    return result;
}

// Lifted lens glass recipe for slider (`!control`) and control (`control`) lenses.
ResolvedGlass
resolveLens(ipr::Size size, bool control, bool dark, std::optional<ipr::Color> controlTint, double displayScale) {
    const double m = shorterSide(size);
    ResolvedGlass result;
    result.backdropScale = {GlassBackdropScale::Kind::Fixed, 1};
    // Clamped by the refraction converter: the amount to at least -60, the height to at most 20.
    result.innerRefractionAmount = std::max((control ? -0.15 : -0.3) * m, -60.0);
    result.innerRefractionHeight = std::min((control ? 0.1 : 0.18) * m, 20.0);
    result.outerRefractionDistance = -1;
    result.blurDistance = -10;
    result.faceBlack = control ? 0 : 0.1;
    result.faceOpacity = 1;
    result.bleedDistance = 1;
    result.bleedDarkenBlend = !dark;
    result.ringShadowWidth = 4;
    result.ringShadowBlurRadius = 3;
    result.ringShadowOffset = 8;
    result.ringShadowOpacity = control ? 0.1 : (dark ? 0.4 : 0.15);
    result.ringShadowMask = 0;
    result.shadowOpacity = control ? 0.001 : 0.0018;
    result.shadowRadius = 8;
    result.shadowOffset = 7;
    result.shadowColor = {0, 0, 0, 1};
    if (!control && controlTint) {
        // Control tint shadow preserves hue, scales HSL saturation to one quarter, and sets lightness
        // to 0.45.
        const auto color = *controlTint;
        const float minimum = std::min({color.red, color.green, color.blue});
        const float maximum = std::max({color.red, color.green, color.blue});
        const float lightness = (minimum + maximum) / 2;
        const float denominator = 1 - std::abs(2 * lightness - 1);
        const float factor = denominator > 0 ? 0.225f / denominator : 0;
        result.shadowColor = {
            0.45f + (color.red - lightness) * factor,
            0.45f + (color.green - lightness) * factor,
            0.45f + (color.blue - lightness) * factor,
            1
        };
    }
    result.lightingAmount = 0.5;
    result.lightingHeight = 1;
    result.lightingSpread = 2 * pi / 3;
    // Offset key-fill lighting by two display pixels.
    result.lightingOffset = -2 / (displayScale > 0 ? displayScale : 1);
    result.highlightSpread = highlightSpread(m);
    result.aberrationAmount = control ? m / 19 : 0;
    result.aberrationOffset = m / 1.8;
    result.aberrationAngle = -pi / 12;
    // Foreground edge band (edge -14 to 0, opacity 1 to 0) fades dispersion in over the outer 14 points;
    // the slider lens has no aberration or foreground refraction, so this band has no visible effect there.
    result.foregroundEdgeStart = -14;
    result.contentLensingAmount = control ? -0.2 * m : 0;
    result.contentLensingHeight = control ? 0.16 * m : 0;
    return result;
}
} // namespace

ResolvedGlass ResolvedGlass::identity() {
    // The rest end of the lens recipe: no refraction, face or shadows, and the foreground's and
    // lighting's resting bands.
    ResolvedGlass result;
    result.faceWhite = 1;
    result.faceSaturation = 1;
    result.ringShadowBlurRadius = 1;
    result.ringShadowMask = 1;
    result.shadowOffset = 8;
    result.lightingAmount = 0.4;
    result.lightingSpread = 5 * pi / 12;
    result.highlightSpread = 80 * pi / 180;
    result.aberrationAngle = pi / 2;
    result.aberrationHeight = 6.6;
    result.foregroundRefractionHeight = 16;
    result.foregroundRefractionOffset = -3.3;
    result.foregroundEdgeOpacityEnd = 1;
    return result;
}

ResolvedGlass
ResolvedGlass::interpolated(const ResolvedGlass &from, const ResolvedGlass &to, double progress) {
    ResolvedGlass result;
    for (auto member :
         {&ResolvedGlass::gradientOvalization,
          &ResolvedGlass::innerRefractionAmount,
          &ResolvedGlass::innerRefractionHeight,
          &ResolvedGlass::outerRefractionAmount,
          &ResolvedGlass::outerRefractionHeight,
          &ResolvedGlass::outerRefractionDistance,
          &ResolvedGlass::outerRefractionOpacity,
          &ResolvedGlass::blurRadius,
          &ResolvedGlass::blurDistance,
          &ResolvedGlass::blurDistance1,
          &ResolvedGlass::blurOpacity0,
          &ResolvedGlass::blurOpacity1,
          &ResolvedGlass::blurOpacity2,
          &ResolvedGlass::blurOpacity3,
          &ResolvedGlass::blurFillRadius,
          &ResolvedGlass::blurFillDarkenOpacity,
          &ResolvedGlass::blurFillLightenOpacity,
          &ResolvedGlass::blurFillNormalOpacity,
          &ResolvedGlass::faceWhite,
          &ResolvedGlass::faceBlack,
          &ResolvedGlass::faceSaturation,
          &ResolvedGlass::faceFillOpacity,
          &ResolvedGlass::faceOpacity,
          &ResolvedGlass::faceMaxLuminance,
          &ResolvedGlass::bleed,
          &ResolvedGlass::bleedBlurRadius,
          &ResolvedGlass::bleedOpacity,
          &ResolvedGlass::bleedDistance,
          &ResolvedGlass::bleedWhite,
          &ResolvedGlass::bleedBlack,
          &ResolvedGlass::bleedSaturation,
          &ResolvedGlass::ringShadowWidth,
          &ResolvedGlass::ringShadowBlurRadius,
          &ResolvedGlass::ringShadowOffset,
          &ResolvedGlass::ringShadowOpacity,
          &ResolvedGlass::ringShadowMask,
          &ResolvedGlass::shadowOpacity,
          &ResolvedGlass::shadowRadius,
          &ResolvedGlass::shadowOffset,
          &ResolvedGlass::lightingAmount,
          &ResolvedGlass::lightingHeight,
          &ResolvedGlass::lightingSpread,
          &ResolvedGlass::lightingOffset,
          &ResolvedGlass::lightingColorBias,
          &ResolvedGlass::highlightSpread,
          &ResolvedGlass::aberrationAmount,
          &ResolvedGlass::aberrationOffset,
          &ResolvedGlass::aberrationAngle,
          &ResolvedGlass::aberrationHeight,
          &ResolvedGlass::foregroundRefractionHeight,
          &ResolvedGlass::foregroundRefractionOffset,
          &ResolvedGlass::foregroundEdgeStart,
          &ResolvedGlass::foregroundEdgeOpacityEnd,
          &ResolvedGlass::contentLensingAmount,
          &ResolvedGlass::contentLensingHeight}) {
        result.*member = lerp(from.*member, to.*member, progress);
    }
    result.shadowColor = {
        static_cast<float>(lerp(from.shadowColor.red, to.shadowColor.red, progress)),
        static_cast<float>(lerp(from.shadowColor.green, to.shadowColor.green, progress)),
        static_cast<float>(lerp(from.shadowColor.blue, to.shadowColor.blue, progress)),
        static_cast<float>(lerp(from.shadowColor.alpha, to.shadowColor.alpha, progress))
    };
    // The fill's level interpolates premultiplied, so a transparent end adds no gray of its own.
    result.faceFillWhite =
        result.faceFillOpacity > 0
            ? lerp(
                  from.faceFillWhite * from.faceFillOpacity, to.faceFillWhite * to.faceFillOpacity, progress
              ) / result.faceFillOpacity
            : to.faceFillWhite;
    result.minimumBackdropMargin = std::max(from.minimumBackdropMargin, to.minimumBackdropMargin);
    result.bleedDarkenBlend = to.bleedDarkenBlend;
    result.backdropScale = to.backdropScale;
    return result;
}

namespace {
// Key and fill highlight height, effect offset, and color bias derived from the pixel length (1 / scale).
// At 1x scale the height cancels the offset, selecting stroke-mode lighting.
ResolvedGlass withPixelLengthLighting(ResolvedGlass glass, double displayScale) {
    const double pixelLength = 1 / (displayScale > 0 ? displayScale : 1);
    glass.lightingHeight = pixelLength < 0.5 ? 1.6 * pixelLength : pixelLength;
    glass.lightingOffset = pixelLength < 0.5 ? -1.6 * pixelLength : -pixelLength;
    glass.lightingColorBias = pixelLength < 0.5 ? -0.3 : -0.25;
    return glass;
}
} // namespace

ResolvedGlass GlassMaterialProvider::resolve(const GlassConfiguration &configuration) {
    const bool dark = configuration.userInterfaceStyle == UserInterfaceStyle::Dark;
    const double tintAmount =
        configuration.tintAmount ? *configuration.tintAmount : GlobalState::shared().glassTintAmount();
    switch (configuration.variant) {
        case GlassVariant::Regular:
            return withPixelLengthLighting(
                resolveRegular(configuration.size, dark, tintAmount), configuration.displayScale
            );
        case GlassVariant::Clear:
            return withPixelLengthLighting(
                resolveClear(configuration.size, tintAmount), configuration.displayScale
            );
        case GlassVariant::Slider:
            return resolveLens(
                configuration.size, false, dark, configuration.controlTint, configuration.displayScale
            );
        case GlassVariant::Control:
            return resolveLens(configuration.size, true, dark, std::nullopt, configuration.displayScale);
    }
    return resolveRegular(configuration.size, dark, tintAmount);
}

ipr::ColorMatrix GlassMaterialProvider::ResolvedStyleProvider::resolveAdaptiveColor(
    ipr::Color color, UserInterfaceStyle colorScheme
) {
    constexpr float minDenominator = 1.0f / 256.0f;
    constexpr float maxBlackClamp = 255.0f / 256.0f;
    const std::array<float, 3> channels{color.red, color.green, color.blue};
    const float maximum = std::max({color.red, color.green, color.blue});
    const float minimum = std::min({color.red, color.green, color.blue});
    std::array<float, 20> matrix{};
    if (maximum == minimum) {
        // Achromatic tint: combine source-over with screen/multiply contrast expansion.
        const float white = std::max(maximum + (1.0f - maximum) * 0.8f, minDenominator);
        const float black = std::min(maximum * 0.2f, maxBlackClamp);
        const float inverseWhite = 1.0f / white;
        const float inverseBlack = 1.0f / (1.0f - black);
        const float gain = 0.25f * inverseWhite * inverseBlack;
        const float bias = (0.75f * maximum * inverseWhite + 1.0f - inverseWhite) * inverseBlack;
        for (size_t row = 0; row < 3; ++row) {
            matrix[row * 5 + row] = gain;
            matrix[row * 5 + 4] = bias;
        }
    } else {
        const bool dark = colorScheme == UserInterfaceStyle::Dark;
        const float saturation = maximum > 0.0f ? (maximum - minimum) / maximum : 0.0f;
        const float achromaticWeight = 1.0f - saturation;
        std::array<float, 3> direction{};
        float normSquared = 0.0f;
        float sum = 0.0f;
        for (size_t column = 0; column < 3; ++column) {
            direction[column] = dark ? channels[column] : 1.0f - channels[column];
            normSquared += direction[column] * direction[column];
            sum += direction[column];
        }
        for (size_t row = 0; row < 3; ++row) {
            const float baseBias = channels[row] - (dark ? 0.0f : 0.5f);
            if (normSquared <= 1e-6f) {
                matrix[row * 5 + row] = -saturation + achromaticWeight * 0.5f;
                matrix[row * 5 + 4] = saturation + achromaticWeight * baseBias;
                continue;
            }
            const float projectionScale =
                dark ? 0.5f / normSquared : 0.3f * (0.5f + 0.5f * channels[row]) / normSquared;
            for (size_t column = 0; column < 3; ++column) {
                matrix[row * 5 + column] = saturation * projectionScale * direction[column];
            }
            matrix[row * 5 + row] += achromaticWeight * 0.5f;
            const float chromaticBias = dark ? channels[row] : channels[row] - sum * projectionScale;
            matrix[row * 5 + 4] = saturation * chromaticBias + achromaticWeight * baseBias;
        }
    }
    matrix[18] = color.alpha;
    return std::bit_cast<ipr::ColorMatrix>(matrix);
}
} // namespace uiui::detail::glass
