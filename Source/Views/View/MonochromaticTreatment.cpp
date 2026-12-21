//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// UIKit's monochromatic treatment and content effects on UIView.

#include "UiUi/Views/View/View.h"
#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include "Scene/VibrantColorMatrixFilter.h"
#include <algorithm>
#include <cmath>

namespace uiui {
namespace {

VibrantColorMatrixConfiguration monochromaticConfiguration(UserInterfaceStyle style) {
    const bool dark = style == UserInterfaceStyle::Dark;
    const float white = dark ? 1 : 0;
    VibrantColorMatrixConfiguration configuration;
    configuration.colorMatrix =
        detail::glass::GlassMaterialProvider::ResolvedStyleProvider::resolveAdaptiveColor(
            {white, white, white, 1}, dark ? UserInterfaceStyle::Dark : UserInterfaceStyle::Light
        );
    return configuration;
}

// Replaces `filter` in the layer's filters by `replacement` (removing it when null), keeping the others
// and their order; a new filter is appended.
void replaceFilter(
    const std::shared_ptr<ipr::Layer> &layer,
    const std::shared_ptr<ipr::Filter> &filter,
    const std::shared_ptr<ipr::Filter> &replacement
) {
    auto filters = layer->filters();
    const auto existing = filter ? std::find(filters.begin(), filters.end(), filter) : filters.end();
    if (existing != filters.end()) {
        if (replacement) {
            *existing = replacement;
        } else {
            filters.erase(existing);
        }
    } else if (replacement) {
        filters.push_back(replacement);
    } else {
        return;
    }
    layer->setFilters(std::move(filters));
}

// The inputs of a vibrantColorMatrix filter. IPR's limit corresponds to Core Animation's inputClamp `c`
// raised to 1 / 2.2 (IPRVibrantColorMatrixFilter.h); zero leaves the color unlimited.
void configureFilter(
    ipr::VibrantColorMatrixFilter &filter, const VibrantColorMatrixConfiguration &configuration
) {
    filter.setColorMatrix(configuration.colorMatrix);
    filter.setClampLimit(
        configuration.maxColorComponent > 0 ? std::pow(configuration.maxColorComponent, 1 / 2.2) : 0
    );
    filter.setPreservesHue(configuration.preservesHue);
}

} // namespace

MonochromaticTreatment View::monochromaticTreatment() const {
    return preferredMonochromaticTreatment();
}

void View::setMonochromaticTreatment(MonochromaticTreatment treatment) {
    const auto previous = preferredMonochromaticTreatment();
    setPreferredMonochromaticTreatment(treatment);
    if (previous == MonochromaticTreatment::None && treatment != MonochromaticTreatment::None) {
        setSuppressMonochromaticTreatment(true);
    }
}

bool View::enableMonochromaticTreatment() const {
    return preferredMonochromaticTreatment() != MonochromaticTreatment::None &&
           !suppressMonochromaticTreatment();
}

void View::setEnableMonochromaticTreatment(bool enable) {
    if (preferredMonochromaticTreatment() != MonochromaticTreatment::None) {
        setSuppressMonochromaticTreatment(!enable);
    }
}

MonochromaticTreatment View::preferredMonochromaticTreatment() const {
    return monochromaticData_ ? monochromaticData_->preferred : MonochromaticTreatment::None;
}

void View::setPreferredMonochromaticTreatment(MonochromaticTreatment treatment) {
    if (preferredMonochromaticTreatment() != treatment) {
        applyMonochromaticInputs(treatment, suppressMonochromaticTreatment());
    }
}

bool View::suppressMonochromaticTreatment() const {
    return monochromaticData_ && monochromaticData_->suppress;
}

void View::setSuppressMonochromaticTreatment(bool suppress) {
    if (suppress != suppressMonochromaticTreatment()) {
        applyMonochromaticInputs(preferredMonochromaticTreatment(), suppress);
    }
}

bool View::shouldRenderWithMonochromatic() const {
    return monochromaticData_ && !monochromaticData_->suppress &&
           monochromaticData_->supported != MonochromaticTreatment::None;
}

std::optional<VibrancyEffect> View::monochromaticContentEffect() const {
    if (!monochromaticData_ || monochromaticData_->suppress ||
        monochromaticData_->supported != MonochromaticTreatment::VibrantColorMatrix ||
        traitCollection_.vibrancy == UserInterfaceVibrancy::None) {
        return std::nullopt;
    }
    return VibrancyEffect::vibrantEffect(
        monochromaticConfiguration(UserInterfaceStyle::Light),
        monochromaticConfiguration(UserInterfaceStyle::Dark),
        1
    );
}

void View::reevaluateSupportedMonochromaticTreatment() {
    if (monochromaticData_) {
        applyMonochromaticInputs(monochromaticData_->preferred, monochromaticData_->suppress);
    }
}

void View::monochromaticTreatmentStateDidChange() {}

MonochromaticTreatment View::supportedTreatmentForTreatment(MonochromaticTreatment treatment) const {
    return treatment;
}

bool View::autoApplyMonochromaticVCM() const {
    return true;
}

void View::applyMonochromaticInputs(MonochromaticTreatment preferred, bool suppress) {
    const auto lifetime = shared_from_this();
    const auto previousSupported =
        monochromaticData_ ? monochromaticData_->supported : MonochromaticTreatment::None;
    const auto supported = preferred != MonochromaticTreatment::None && !suppress
                               ? supportedTreatmentForTreatment(preferred)
                               : MonochromaticTreatment::None;
    const bool keepsData = preferred != MonochromaticTreatment::None || suppress;
    if (supported == previousSupported) {
        if (!monochromaticData_) {
            if (keepsData) {
                monochromaticData_ = MonochromaticData{preferred, suppress, supported};
                applyMonochromaticData();
            }
            return;
        }
        if (!keepsData) {
            removeMonochromaticData();
            monochromaticData_.reset();
            return;
        }
        const bool suppressionChanged = monochromaticData_->suppress != suppress;
        monochromaticData_->preferred = preferred;
        monochromaticData_->suppress = suppress;
        if (suppressionChanged) {
            applyMonochromaticData();
        }
        return;
    }
    if (monochromaticData_) {
        removeMonochromaticData();
        monochromaticData_.reset();
    }
    if (keepsData) {
        monochromaticData_ = MonochromaticData{preferred, suppress, supported};
        applyMonochromaticData();
    }
    monochromaticTreatmentStateDidChange();
}

// MonochromaticDataVCM's apply for views that auto-apply it: a vibrantColorMatrix filter named
// "monochromaticVCM" (inputBackdropAware true) on the view's layer, enabled while the treatment is not
// suppressed and the trait collection's _vibrancy is nonzero. UIKit keeps a disabled filter in the layer's
// filters; IPR filters have no enabled state, so the filter is removed while disabled.
void View::applyMonochromaticData() {
    if (!monochromaticData_ || monochromaticData_->supported != MonochromaticTreatment::VibrantColorMatrix ||
        !autoApplyMonochromaticVCM()) {
        removeMonochromaticData();
        return;
    }
    const bool enabled =
        !monochromaticData_->suppress && traitCollection_.vibrancy != UserInterfaceVibrancy::None;
    if (!enabled) {
        removeMonochromaticData();
        return;
    }
    if (!monochromaticVCMFilter_) {
        monochromaticVCMFilter_ = std::make_shared<ipr::VibrantColorMatrixFilter>();
        monochromaticVCMFilter_->setBackdropAware(true);
        replaceFilter(layer_, nullptr, monochromaticVCMFilter_);
    }
    configureFilter(
        *monochromaticVCMFilter_, monochromaticConfiguration(traitCollection_.userInterfaceStyle)
    );
}

void View::removeMonochromaticData() {
    if (monochromaticVCMFilter_) {
        replaceFilter(layer_, monochromaticVCMFilter_, nullptr);
        monochromaticVCMFilter_.reset();
    }
}

void View::setContentEffects(std::vector<VibrancyEffect> effects) {
    if (effects == contentEffects_) {
        return;
    }
    const auto lifetime = shared_from_this();
    contentEffects_ = std::move(effects);
    updateContentEffects();
}

std::optional<Color> View::contentEffectTintColor() const {
    if (contentEffects_.empty()) {
        return std::nullopt;
    }
    return Color::withWhite(1, static_cast<float>(contentEffects_.front().tintAlpha()));
}

void View::updateContentEffects() {
    if (contentEffects_.empty()) {
        if (contentEffectFilter_) {
            replaceFilter(outermostLayer(), contentEffectFilter_, nullptr);
            contentEffectFilter_.reset();
        }
        contentEffectsAssertion_.reset();
        return;
    }
    if (!contentEffectsAssertion_) {
        contentEffectsAssertion_ = takeMultiLayerAssertion();
    }
    outermostLayer()->setAllowsGroupBlending(false);
    if (!contentEffectFilter_) {
        contentEffectFilter_ = std::make_shared<ipr::VibrantColorMatrixFilter>();
        contentEffectFilter_->setBackdropAware(true);
        replaceFilter(outermostLayer(), nullptr, contentEffectFilter_);
    }
    configureFilter(*contentEffectFilter_, contentEffects_.front().configuration(traitCollection_));
}

void View::updateMonochromaticTraits(const TraitCollection &previous) {
    if (!contentEffects_.empty() && previous.userInterfaceStyle != traitCollection_.userInterfaceStyle) {
        updateContentEffects();
    }
    if (monochromaticData_ && (previous.userInterfaceStyle != traitCollection_.userInterfaceStyle ||
                               previous.vibrancy != traitCollection_.vibrancy)) {
        applyMonochromaticData();
    }
}

} // namespace uiui
