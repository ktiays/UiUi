//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Interactions/TargetedPreview/TargetedPreview.h"
#include "UiUi/Views/View/Axis.h"
#include <cstdint>
#include <memory>

namespace uiui {

struct PointerEffectSettings {
    double defaultPointerCornerRadius = 8;
    double slipFactorX = 0.099;
    double slipFactorY = 0.09;
    double parallaxAmount = 0.3;
    double maxSlipPoints = 15;
    double scaleUpPoints = 4;
    double scaleUpAnimationResponse = 0.32;
    double scaleUpAnimationDampingRatio = 0.7;
    double dampedAnimationResponse = 0.4;
    double dampedAnimationDampingRatio = 1;
    double liftForceFloor = 0.1;
    double liftForceExponent = 0.2;
    // -liftProgress: damping ratio 1, response 0.5.
    double liftProgressDampingRatio = 1;
    double liftProgressResponse = 0.5;
    ipr::Point plasmaRubberbandFactor{0.2, 0.2};
    double plasmaParallaxFactor = 0.5;
    double plasmaLensParallaxFactor = 0.5;
};

// UIPointerEffect.TintMode.
enum class PointerEffectTintMode { None = 0, Overlay = 1, Underlay = 2 };

// Option bits describing how a pointer effect renders and positions the pointer and platter.
namespace pointerStyleOption {
constexpr uint64_t SystemPointer = 1ULL << 0;
constexpr uint64_t MergesWithContent = 1ULL << 1;
constexpr uint64_t TintOverlay = 1ULL << 2;
constexpr uint64_t TintUnderlay = 1ULL << 3;
constexpr uint64_t Shadow = 1ULL << 4;
constexpr uint64_t ScalesContent = 1ULL << 5;
constexpr uint64_t ShapeScalesWithContent = 1ULL << 6;
constexpr uint64_t ResolvesBySize = 1ULL << 7;
constexpr uint64_t ContentSlipIsPointerSlip = 1ULL << 8;
constexpr uint64_t TintTakesPointerShape = 1ULL << 9;
constexpr uint64_t SystemShape = 1ULL << 10;
constexpr uint64_t SuppressesSpecular = 1ULL << 11;
constexpr uint64_t TintScalesInversely = 1ULL << 12;
constexpr uint64_t TintUsesPointerMaterial = 1ULL << 13;
constexpr uint64_t SkipsArbiter = 1ULL << 14;
constexpr uint64_t Lens = 1ULL << 15;
} // namespace pointerStyleOption

class PointerEffect : public std::enable_shared_from_this<PointerEffect> {
    public:
    enum class Kind { Automatic, Highlight, Lift, Hover };

    static std::shared_ptr<PointerEffect> effectWithPreview(TargetedPreview preview);

    explicit PointerEffect(TargetedPreview preview) : preview_(std::move(preview)) {}

    virtual ~PointerEffect() = default;

    virtual Kind kind() const {
        return Kind::Automatic;
    }

    const TargetedPreview &preview() const {
        return preview_;
    }

    virtual uint64_t options() const {
        return pointerStyleOption::ResolvesBySize;
    }

    // The highlight effect settings.
    virtual const PointerEffectSettings &settings() const;

    // None with the plasma pointer (both without).
    virtual Axis constrainedAxes() const {
        return Axis::Neither;
    }

    virtual bool useSoftShadow() const {
        return true;
    }

    virtual bool allowsSanitization() const {
        return true;
    }

    virtual std::shared_ptr<PointerEffect> copy() const;

    // The same class and equal previews.
    virtual bool isEqual(const PointerEffect &other) const;

    // The highlight effect settings.
    static const PointerEffectSettings &highlightEffectSettings();

    // The lift effect settings: slip 0.055, scale-up 7.6 points, parallax 1, corner radius 0.
    static const PointerEffectSettings &liftEffectSettings();

    // The hover effect settings: slip 1, scale-up 6 points, no plasma rubber band.
    static const PointerEffectSettings &hoverEffectSettings();

    protected:
    TargetedPreview preview_;
};

// UIPointerHighlightEffect.
class PointerHighlightEffect : public PointerEffect {
    public:
    using PointerEffect::PointerEffect;

    static std::shared_ptr<PointerEffect> effectWithPreview(TargetedPreview preview);

    Kind kind() const override {
        return Kind::Highlight;
    }

    uint64_t options() const override {
        return pointerStyleOption::SystemPointer | pointerStyleOption::ScalesContent |
               pointerStyleOption::ResolvesBySize | pointerStyleOption::SystemShape |
               pointerStyleOption::Lens;
    }

    std::shared_ptr<PointerEffect> copy() const override;
};

// UIPointerLiftEffect.
class PointerLiftEffect : public PointerEffect {
    public:
    using PointerEffect::PointerEffect;

    static std::shared_ptr<PointerEffect> effectWithPreview(TargetedPreview preview);

    Kind kind() const override {
        return Kind::Lift;
    }

    uint64_t options() const override {
        return pointerStyleOption::SystemPointer | pointerStyleOption::Shadow |
               pointerStyleOption::ScalesContent | pointerStyleOption::ResolvesBySize |
               pointerStyleOption::SystemShape;
    }

    const PointerEffectSettings &settings() const override;

    std::shared_ptr<PointerEffect> copy() const override;
};

// UIPointerHoverEffect.
class PointerHoverEffect : public PointerEffect {
    public:
    // The overlay tint and scaled content.
    explicit PointerHoverEffect(TargetedPreview preview) : PointerEffect(std::move(preview)) {}

    static std::shared_ptr<PointerHoverEffect> effectWithPreview(TargetedPreview preview);

    Kind kind() const override {
        return Kind::Hover;
    }

    uint64_t options() const override;

    Axis constrainedAxes() const override {
        return Axis::Neither;
    }

    const PointerEffectSettings &settings() const override;

    PointerEffectTintMode preferredTintMode() const {
        return preferredTintMode_;
    }

    void setPreferredTintMode(PointerEffectTintMode mode) {
        preferredTintMode_ = mode;
    }

    bool prefersShadow() const {
        return prefersShadow_;
    }

    void setPrefersShadow(bool prefers) {
        prefersShadow_ = prefers;
    }

    bool prefersScaledContent() const {
        return prefersScaledContent_;
    }

    void setPrefersScaledContent(bool prefers) {
        prefersScaledContent_ = prefers;
    }

    bool tintViewTakesOnPointerShape() const {
        return tintViewTakesOnPointerShape_;
    }

    void setTintViewTakesOnPointerShape(bool takes) {
        tintViewTakesOnPointerShape_ = takes;
    }

    bool tintViewUsesPointerMaterial() const {
        return tintViewUsesPointerMaterial_;
    }

    void setTintViewUsesPointerMaterial(bool uses) {
        tintViewUsesPointerMaterial_ = uses;
    }

    std::shared_ptr<PointerEffect> copy() const override;

    bool isEqual(const PointerEffect &other) const override;

    private:
    PointerEffectTintMode preferredTintMode_ = PointerEffectTintMode::Overlay;
    bool prefersShadow_ = false;
    bool prefersScaledContent_ = true;
    bool tintViewTakesOnPointerShape_ = false;
    bool tintViewUsesPointerMaterial_ = false;
};

} // namespace uiui
