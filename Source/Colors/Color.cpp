//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Colors/Color.h"
#include "Source/Colors/Internal/SystemColors.h"
#include "Source/Glass/GlassMaterialProvider/GlassMaterialProvider.h"
#include <algorithm>
#include <iterator>
#include <stdexcept>

namespace uiui {
namespace detail {
class DynamicColor {
    public:
    virtual ~DynamicColor() = default;

    virtual ipr::Color resolve(const TraitCollection &traits) const = 0;

    virtual bool isEqual(const DynamicColor &other) const {
        return this == &other;
    }

    static Color make(std::shared_ptr<const DynamicColor> dynamic) {
        return Color(std::move(dynamic));
    }
};

namespace {
size_t variantIndex(const TraitCollection &traits) {
    return (traits.userInterfaceStyle == UserInterfaceStyle::Dark ? 4 : 0) +
           (traits.accessibilityContrast == AccessibilityContrast::High ? 2 : 0) +
           (traits.userInterfaceLevel == UserInterfaceLevel::Elevated ? 1 : 0);
}

class SystemDynamicColor final : public DynamicColor {
    public:
    explicit SystemDynamicColor(SystemColor color) : variants_(systemColorVariants(color)) {}

    ipr::Color resolve(const TraitCollection &traits) const override {
        return variants_[variantIndex(traits)];
    }

    private:
    const SystemColorVariants &variants_;
};

class ProviderDynamicColor final : public DynamicColor {
    public:
    explicit ProviderDynamicColor(Color::Provider provider) : provider_(std::move(provider)) {}

    ipr::Color resolve(const TraitCollection &traits) const override {
        return provider_(traits).components(traits);
    }

    private:
    Color::Provider provider_;
};

class AlphaDynamicColor final : public DynamicColor {
    public:
    AlphaDynamicColor(Color base, float alpha) : base_(std::move(base)), alpha_(alpha) {}

    ipr::Color resolve(const TraitCollection &traits) const override {
        auto components = base_.components(traits);
        components.alpha = alpha_;
        return components;
    }

    bool isEqual(const DynamicColor &other) const override {
        const auto alpha = dynamic_cast<const AlphaDynamicColor *>(&other);
        return alpha && alpha->alpha_ == alpha_ && alpha->base_ == base_;
    }

    private:
    Color base_;
    float alpha_;
};

Color systemColor(SystemColor color) {
    return DynamicColor::make(std::make_shared<SystemDynamicColor>(color));
}
} // namespace
} // namespace detail

Color Color::dynamic(Provider provider) {
    if (!provider) {
        throw std::invalid_argument("A dynamic color requires a provider");
    }
    return Color(std::make_shared<detail::ProviderDynamicColor>(std::move(provider)));
}

Color Color::resolvedColor(const TraitCollection &traits) const {
    return dynamic_ ? Color(dynamic_->resolve(traits)) : *this;
}

ipr::Color Color::components(const TraitCollection &traits) const {
    return dynamic_ ? dynamic_->resolve(traits) : components_;
}

Color Color::withAlphaComponent(float alpha) const {
    if (!dynamic_) {
        auto components = components_;
        components.alpha = alpha;
        return Color(components);
    }
    return Color(std::make_shared<detail::AlphaDynamicColor>(*this, alpha));
}

namespace {
// The configuration of a vibrant matrix that keeps each channel (gain 1) and adds `offset`.
VibrantColorMatrixConfiguration offsetConfiguration(float offset) {
    VibrantColorMatrixConfiguration configuration;
    configuration.colorMatrix.m15 = configuration.colorMatrix.m25 = configuration.colorMatrix.m35 = offset;
    return configuration;
}

TraitCollection withStyle(TraitCollection traits, UserInterfaceStyle style) {
    traits.userInterfaceStyle = style;
    return traits;
}
} // namespace

std::optional<VibrancyEffect> Color::resolvedMaterial(const TraitCollection &traits) const {
    if (traits.userInterfaceRenderingMode != UserInterfaceRenderingMode::Materials ||
        traits.vibrancy != UserInterfaceVibrancy::Vibrant || !dynamic_) {
        return std::nullopt;
    }
    if (*this == label()) {
        return VibrancyEffect::vibrantEffect(offsetConfiguration(-1), offsetConfiguration(0.95f), 1);
    }
    if (*this == secondaryLabel()) {
        return VibrancyEffect::vibrantEffect(offsetConfiguration(-0.4f), offsetConfiguration(0.3f), 1);
    }
    if (*this == tertiaryLabel()) {
        return VibrancyEffect::vibrantEffect(offsetConfiguration(-0.3f), offsetConfiguration(0.2f), 1);
    }
    static const Color adaptiveColors[] = {
        systemRed(),
        systemOrange(),
        systemYellow(),
        systemGreen(),
        systemTeal(),
        systemMint(),
        systemCyan(),
        systemBlue(),
        systemIndigo(),
        systemPurple(),
        systemPink(),
        systemGray(),
        systemBrown(),
        separator(),
    };
    if (std::find(std::begin(adaptiveColors), std::end(adaptiveColors), *this) == std::end(adaptiveColors)) {
        return std::nullopt;
    }
    using Provider = detail::glass::GlassMaterialProvider::ResolvedStyleProvider;
    VibrantColorMatrixConfiguration light;
    light.colorMatrix = Provider::resolveAdaptiveColor(
        components(withStyle(traits, UserInterfaceStyle::Light)), UserInterfaceStyle::Light
    );
    VibrantColorMatrixConfiguration dark;
    dark.colorMatrix = Provider::resolveAdaptiveColor(
        components(withStyle(traits, UserInterfaceStyle::Dark)), UserInterfaceStyle::Dark
    );
    return VibrancyEffect::vibrantEffect(light, dark, 1);
}

bool Color::operator==(const Color &other) const {
    if (dynamic_ || other.dynamic_) {
        return dynamic_ && other.dynamic_ &&
               (dynamic_ == other.dynamic_ || dynamic_->isEqual(*other.dynamic_));
    }
    return components_ == other.components_;
}

Color Color::black() {
    return withWhite(0);
}

Color Color::darkGray() {
    return withWhite(1.f / 3);
}

Color Color::lightGray() {
    return withWhite(2.f / 3);
}

Color Color::white() {
    return withWhite(1);
}

Color Color::gray() {
    return withWhite(0.5f);
}

Color Color::red() {
    return {1, 0, 0};
}

Color Color::green() {
    return {0, 1, 0};
}

Color Color::blue() {
    return {0, 0, 1};
}

Color Color::cyan() {
    return {0, 1, 1};
}

Color Color::yellow() {
    return {1, 1, 0};
}

Color Color::magenta() {
    return {1, 0, 1};
}

Color Color::orange() {
    return {1, 0.5f, 0};
}

Color Color::purple() {
    return {0.5f, 0, 0.5f};
}

Color Color::brown() {
    return {0.6f, 0.4f, 0.2f};
}

Color Color::clear() {
    return withWhite(0, 0);
}

Color Color::lightText() {
    return withWhite(1, 0.6f);
}

Color Color::darkText() {
    return withWhite(0);
}

#define UIUI_SYSTEM_COLOR(name, value)                                                                       \
    Color Color::name() {                                                                                    \
        static const Color color = detail::systemColor(detail::SystemColor::value);                          \
        return color;                                                                                        \
    }

UIUI_SYSTEM_COLOR(systemRed, SystemRed)
UIUI_SYSTEM_COLOR(systemOrange, SystemOrange)
UIUI_SYSTEM_COLOR(systemYellow, SystemYellow)
UIUI_SYSTEM_COLOR(systemGreen, SystemGreen)
UIUI_SYSTEM_COLOR(systemMint, SystemMint)
UIUI_SYSTEM_COLOR(systemTeal, SystemTeal)
UIUI_SYSTEM_COLOR(systemCyan, SystemCyan)
UIUI_SYSTEM_COLOR(systemBlue, SystemBlue)
UIUI_SYSTEM_COLOR(systemIndigo, SystemIndigo)
UIUI_SYSTEM_COLOR(systemPurple, SystemPurple)
UIUI_SYSTEM_COLOR(systemPink, SystemPink)
UIUI_SYSTEM_COLOR(systemBrown, SystemBrown)
UIUI_SYSTEM_COLOR(systemGray, SystemGray)
UIUI_SYSTEM_COLOR(systemGray2, SystemGray2)
UIUI_SYSTEM_COLOR(systemGray3, SystemGray3)
UIUI_SYSTEM_COLOR(systemGray4, SystemGray4)
UIUI_SYSTEM_COLOR(systemGray5, SystemGray5)
UIUI_SYSTEM_COLOR(systemGray6, SystemGray6)
UIUI_SYSTEM_COLOR(label, Label)
UIUI_SYSTEM_COLOR(secondaryLabel, SecondaryLabel)
UIUI_SYSTEM_COLOR(tertiaryLabel, TertiaryLabel)
UIUI_SYSTEM_COLOR(quaternaryLabel, QuaternaryLabel)
UIUI_SYSTEM_COLOR(link, Link)
UIUI_SYSTEM_COLOR(placeholderText, PlaceholderText)
UIUI_SYSTEM_COLOR(separator, Separator)
UIUI_SYSTEM_COLOR(opaqueSeparator, OpaqueSeparator)
UIUI_SYSTEM_COLOR(systemBackground, SystemBackground)
UIUI_SYSTEM_COLOR(secondarySystemBackground, SecondarySystemBackground)
UIUI_SYSTEM_COLOR(tertiarySystemBackground, TertiarySystemBackground)
UIUI_SYSTEM_COLOR(systemGroupedBackground, SystemGroupedBackground)
UIUI_SYSTEM_COLOR(secondarySystemGroupedBackground, SecondarySystemGroupedBackground)
UIUI_SYSTEM_COLOR(tertiarySystemGroupedBackground, TertiarySystemGroupedBackground)
UIUI_SYSTEM_COLOR(systemFill, SystemFill)
UIUI_SYSTEM_COLOR(secondarySystemFill, SecondarySystemFill)
UIUI_SYSTEM_COLOR(tertiarySystemFill, TertiarySystemFill)
UIUI_SYSTEM_COLOR(quaternarySystemFill, QuaternarySystemFill)

UIUI_SYSTEM_COLOR(tintColor, SystemBlue)
UIUI_SYSTEM_COLOR(groupTableViewBackground, SystemGroupedBackground)

#undef UIUI_SYSTEM_COLOR

// Fixed legacy background colors.
Color Color::scrollViewTexturedBackground() {
    return {111 / 255.f, 113 / 255.f, 121 / 255.f, 1};
}

Color Color::underPageBackground() {
    return {181 / 255.f, 183 / 255.f, 189 / 255.f, 1};
}

Color Color::viewFlipsideBackground() {
    return {31 / 255.f, 33 / 255.f, 36 / 255.f, 1};
}
} // namespace uiui
