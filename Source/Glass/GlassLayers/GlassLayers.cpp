//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Glass/GlassLayers/GlassLayers.h"
#include "Scene/BackdropLayer.h"
#include "Scene/GlassBackgroundFilter.h"
#include "Scene/GlassForegroundFilter.h"
#include "Scene/SDFElementLayer.h"
#include "Scene/SDFLayer.h"
#include "Scene/VibrantColorMatrixFilter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace uiui::detail::glass {
namespace {
constexpr ipr::ColorMatrix makeLuminanceChromaMatrix(float luminanceGain, float chromaGain, float bias) {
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
} // namespace

const ipr::ColorMatrix highlightVibrancy = makeLuminanceChromaMatrix(0.912f, 1.1765f, 0.147f);

void applyBackground(ipr::GlassBackgroundFilter &filter, const ResolvedGlass &glass) {
    const auto f = [](double value) { return static_cast<float>(value); };
    filter.setKeyFillHighlight(
        {glass.lightingAmount,
         glass.lightingHeight,
         std::numbers::pi / 2,
         glass.lightingSpread,
         glass.lightingOffset,
         glass.lightingColorBias,
         0.75}
    );
    filter.setInnerRefraction({glass.innerRefractionAmount, glass.innerRefractionHeight});
    filter.setOuterRefraction(
        {glass.outerRefractionAmount,
         glass.outerRefractionHeight,
         {f(glass.outerRefractionDistance), 0},
         glass.outerRefractionOpacity}
    );
    filter.setBlur(
        {glass.blurRadius,
         {f(glass.blurDistance), f(glass.blurDistance1), 0, 0},
         {f(glass.blurOpacity0), f(glass.blurOpacity1), f(glass.blurOpacity2), f(glass.blurOpacity3)}}
    );
    filter.setBlurFill(
        {glass.blurFillRadius,
         glass.blurFillDarkenOpacity,
         glass.blurFillLightenOpacity,
         glass.blurFillNormalOpacity}
    );
    // Convert the SDR face luminance limit into the filter's inverted clamp threshold.
    filter.setFace(
        {{f(glass.faceWhite), f(glass.faceBlack), f(glass.faceSaturation)},
         {f(glass.faceFillWhite), f(glass.faceFillWhite), f(glass.faceFillWhite), f(glass.faceFillOpacity)},
         glass.faceOpacity,
         1 - std::clamp(glass.faceMaxLuminance, 0.0, 1.0)}
    );
    filter.setBleed(
        {glass.bleed,
         glass.bleed,
         glass.bleedBlurRadius,
         glass.bleedOpacity,
         {f(glass.bleedDistance), 0},
         {f(glass.bleedWhite), f(glass.bleedBlack), f(glass.bleedSaturation)},
         glass.bleedDarkenBlend}
    );
    filter.setRingShadow(
        {glass.ringShadowWidth,
         glass.ringShadowBlurRadius,
         glass.ringShadowOffset,
         glass.ringShadowOpacity,
         glass.ringShadowMask}
    );
}

void applyForeground(ipr::GlassForegroundFilter &filter, const ResolvedGlass &glass) {
    filter.setRefractionAmount(0);
    filter.setRefractionHeight(glass.foregroundRefractionHeight);
    filter.setRefractionOffset(glass.foregroundRefractionOffset);
    filter.setAberrationAmount(glass.aberrationAmount);
    filter.setAberrationHeight(glass.aberrationHeight);
    filter.setAberrationOffset(glass.aberrationOffset);
    filter.setAberrationAngle(glass.aberrationAngle);
    filter.setEdgeStart(glass.foregroundEdgeStart);
    filter.setEdgeEnd(0);
    filter.setEdgeOpacityStart(1);
    filter.setEdgeOpacityEnd(glass.foregroundEdgeOpacityEnd);
}

void applyDropShadow(ipr::GlassBackgroundFilter &filter, const ResolvedGlass &glass) {
    filter.setDropShadow({glass.shadowOpacity, glass.shadowRadius, 0, glass.shadowOffset, glass.shadowColor});
}

void applyHighlight(ipr::SDFKeyFillHighlightEffect &effect, const ResolvedGlass &glass) {
    // Both lights are white, 1 pt high with amount 0.5, unscaled and unoffset; the key light at
    // angle 0 and the fill light opposite it.
    effect.keyColor = {1, 1, 1, 1};
    effect.keyHeight = 1;
    effect.keyAngle = 0;
    effect.keySpread = glass.highlightSpread;
    effect.keyAmount = 0.5;
    effect.fillColor = {1, 1, 1, 1};
    effect.fillHeight = 1;
    effect.fillAngle = std::numbers::pi;
    effect.fillSpread = glass.highlightSpread;
    effect.fillAmount = 0.5;
}

double backdropScale(const ResolvedGlass &glass, double pixelLength) {
    if (glass.backdropScale.kind == GlassBackdropScale::Kind::Fixed) {
        return glass.backdropScale.value;
    }
    // Select the lowest capture scale whose blur attenuation keeps high-frequency leakage within threshold.
    constexpr double pi = std::numbers::pi;
    constexpr double threshold = 0.05;
    constexpr std::array<double, 3> buckets{0.125, 0.25, 0.5};
    constexpr std::array<double, 4> thirdBuckets{0.125, 0.25, 1.0 / 3.0, 0.5};
    const double blur = glass.blurRadius * glass.blurOpacity0;
    const double blurFillRadius = glass.blurFillRadius;
    const double blurFillOpacity = std::clamp(glass.blurFillNormalOpacity, 0.0, 1.0);
    const double faceFillOpacity = std::clamp(glass.faceFillOpacity, 0.0, 1.0);
    const auto leak = [&](double bucket) {
        const auto attenuation = [&](double radius) {
            return std::exp(-pi * pi * radius * radius * bucket * bucket * 0.25);
        };
        return (1.0 - faceFillOpacity) *
               (blurFillOpacity * attenuation(blurFillRadius) + (1.0 - blurFillOpacity) * attenuation(blur));
    };
    const auto choose = [&](const auto &candidates) {
        for (const double bucket : candidates) {
            if (leak(bucket) <= threshold) {
                return bucket;
            }
        }
        return candidates.back();
    };
    if (pixelLength > 1.0 / 3.0 + 1e-6) {
        return choose(buckets);
    }
    return choose(thirdBuckets);
}

double sdfBackdropMargin(const ResolvedGlass &glass) {
    // Capture margin covers the largest sampling reach across refraction, edge bleed, and key-fill lighting,
    // and the recipe's least margin.
    double refraction = std::max(0.0, glass.innerRefractionAmount);
    if (glass.outerRefractionOpacity != 0 && glass.outerRefractionHeight != 0) {
        refraction = std::max(refraction, glass.outerRefractionAmount);
    }
    const double bleed = glass.bleedOpacity != 0 && glass.bleed != 0 ? std::abs(glass.bleed) : 0;
    const double keyFill = std::max(0.0, -glass.lightingOffset);
    return std::max({refraction, bleed, keyFill, glass.minimumBackdropMargin});
}

ipr::SDFKeyFillHighlightEffect makeHighlight() {
    ipr::SDFKeyFillHighlightEffect result;
    result.curvature = 0.75;
    result.diffuseHeightScale = 8;
    result.diffuseAmountScale = 0.15;
    result.diffuseSpreadScale = 0.65;
    return result;
}

GlassLayers::GlassLayers(
    std::shared_ptr<ipr::SDFLayer> contour, std::shared_ptr<ipr::SDFLayer> highlightContour
) {
    using namespace ipr;
    auto background = std::make_shared<BackdropLayer>();
    background_ = std::make_shared<GlassBackgroundFilter>();
    contour->setEffect(SDFOutputEffect{});
    background_->setShape(contour);
    background->setFilters({background_});
    // An ordinary layer whose only filter is the vibrant matrix: the highlight contour, a composited
    // sublayer, is its coverage, and the matrix maps what lies beneath (not backdrop-aware).
    auto highlightLayer = std::make_shared<Layer>();
    highlightLayer->addSublayer(highlightContour);
    highlightContour_ = highlightContour;
    highlight_ = makeHighlight();
    highlightContour_->setEffect(highlight_);
    auto vibrant = std::make_shared<VibrantColorMatrixFilter>();
    vibrant->setClampLimit(1);
    vibrant->setColorMatrix(highlightVibrancy);
    highlightLayer->setFilters({vibrant});
    stages_ = {background, highlightLayer};
}

GlassLayers::~GlassLayers() = default;

// Propagates the material's gradient ovalization to every SDF element layer in `layer`'s subtree,
// steering each element's gradient toward its elliptical radial direction by `value`.
static void applyOvalization(ipr::Layer &layer, double value) {
    for (const auto &sublayer : layer.sublayers()) {
        if (auto *element = dynamic_cast<ipr::SDFElementLayer *>(sublayer.get())) {
            element->setGradientOvalization(value);
        } else {
            applyOvalization(*sublayer, value);
        }
    }
}

void GlassLayers::apply(const ResolvedGlass &glass) {
    if (applied_ && glass_ == glass) {
        return;
    }
    applied_ = true;
    glass_ = glass;
    applyBackground(*background_, glass);
    applyOvalization(*background_->shape(), glass.gradientOvalization);
    applyOvalization(*highlightContour_, glass.gradientOvalization);
    applyDropShadow(*background_, glass);
    applyHighlight(highlight_, glass);
    highlightContour_->setEffect(highlight_);
    applyBackdrop();
}

void GlassLayers::setDisplayScale(double displayScale) {
    displayScale = displayScale > 0 ? displayScale : 1;
    if (displayScale_ == displayScale) {
        return;
    }
    displayScale_ = displayScale;
    applyBackdrop();
}

void GlassLayers::applyBackdrop() {
    auto &backdrop = static_cast<ipr::BackdropLayer &>(*stages_[0]);
    backdrop.setScale(backdropScale(glass_, 1 / displayScale_));
}
} // namespace uiui::detail::glass
