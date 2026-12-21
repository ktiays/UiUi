//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Interactions/PointerInteraction/PointerEffect.h"
#include <typeinfo>

namespace uiui {

const PointerEffectSettings &PointerEffect::highlightEffectSettings() {
    static const PointerEffectSettings settings{};
    return settings;
}

const PointerEffectSettings &PointerEffect::liftEffectSettings() {
    static const PointerEffectSettings settings = [] {
        PointerEffectSettings lift;
        lift.slipFactorX = 0.055;
        lift.slipFactorY = 0.055;
        lift.scaleUpPoints = 7.6;
        lift.parallaxAmount = 1;
        lift.defaultPointerCornerRadius = 0;
        return lift;
    }();
    return settings;
}

const PointerEffectSettings &PointerEffect::hoverEffectSettings() {
    static const PointerEffectSettings settings = [] {
        PointerEffectSettings hover;
        hover.slipFactorX = 1;
        hover.slipFactorY = 1;
        hover.scaleUpPoints = 6;
        hover.plasmaRubberbandFactor = {0, 0};
        return hover;
    }();
    return settings;
}

std::shared_ptr<PointerEffect> PointerEffect::effectWithPreview(TargetedPreview preview) {
    return std::make_shared<PointerEffect>(std::move(preview));
}

const PointerEffectSettings &PointerEffect::settings() const {
    return highlightEffectSettings();
}

std::shared_ptr<PointerEffect> PointerEffect::copy() const {
    return std::make_shared<PointerEffect>(preview_);
}

bool PointerEffect::isEqual(const PointerEffect &other) const {
    // isKindOfClass: of the receiver's class, and equal previews.
    return typeid(*this) == typeid(other) && preview_ == other.preview_;
}

std::shared_ptr<PointerEffect> PointerHighlightEffect::effectWithPreview(TargetedPreview preview) {
    return std::make_shared<PointerHighlightEffect>(std::move(preview));
}

std::shared_ptr<PointerEffect> PointerHighlightEffect::copy() const {
    return std::make_shared<PointerHighlightEffect>(preview_);
}

std::shared_ptr<PointerEffect> PointerLiftEffect::effectWithPreview(TargetedPreview preview) {
    return std::make_shared<PointerLiftEffect>(std::move(preview));
}

const PointerEffectSettings &PointerLiftEffect::settings() const {
    return liftEffectSettings();
}

std::shared_ptr<PointerEffect> PointerLiftEffect::copy() const {
    return std::make_shared<PointerLiftEffect>(preview_);
}

std::shared_ptr<PointerHoverEffect> PointerHoverEffect::effectWithPreview(TargetedPreview preview) {
    return std::make_shared<PointerHoverEffect>(std::move(preview));
}

uint64_t PointerHoverEffect::options() const {
    uint64_t options = pointerStyleOption::SystemPointer;
    if (preferredTintMode_ == PointerEffectTintMode::Overlay) {
        options |= pointerStyleOption::TintOverlay;
    } else if (preferredTintMode_ == PointerEffectTintMode::Underlay) {
        options |= pointerStyleOption::TintUnderlay;
    }
    if (prefersShadow_) {
        options |= pointerStyleOption::Shadow;
    }
    if (prefersScaledContent_) {
        options |= pointerStyleOption::ScalesContent;
    }
    if (tintViewTakesOnPointerShape_) {
        options |= pointerStyleOption::TintTakesPointerShape | pointerStyleOption::SystemShape;
    }
    if (tintViewUsesPointerMaterial_) {
        options &= ~pointerStyleOption::TintOverlay;
        options |= pointerStyleOption::TintUnderlay | pointerStyleOption::TintUsesPointerMaterial;
    }
    return options;
}

const PointerEffectSettings &PointerHoverEffect::settings() const {
    return hoverEffectSettings();
}

std::shared_ptr<PointerEffect> PointerHoverEffect::copy() const {
    auto copy = std::make_shared<PointerHoverEffect>(preview_);
    copy->preferredTintMode_ = preferredTintMode_;
    copy->prefersScaledContent_ = prefersScaledContent_;
    copy->prefersShadow_ = prefersShadow_;
    copy->tintViewTakesOnPointerShape_ = tintViewTakesOnPointerShape_;
    copy->tintViewUsesPointerMaterial_ = tintViewUsesPointerMaterial_;
    return copy;
}

bool PointerHoverEffect::isEqual(const PointerEffect &other) const {
    if (!PointerEffect::isEqual(other)) {
        return false;
    }
    const auto &hover = static_cast<const PointerHoverEffect &>(other);
    return hover.preferredTintMode_ == preferredTintMode_ &&
           hover.prefersScaledContent_ == prefersScaledContent_ && hover.prefersShadow_ == prefersShadow_ &&
           hover.tintViewTakesOnPointerShape_ == tintViewTakesOnPointerShape_ &&
           hover.tintViewUsesPointerMaterial_ == tintViewUsesPointerMaterial_;
}

} // namespace uiui
