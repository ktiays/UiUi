//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Colors/Internal/ControlColors.h"
#include <cmath>

namespace uiui::detail {
Color controlForegroundColor() {
    static const Color color = Color::dynamic([](const TraitCollection &traits) {
        if (traits.userInterfaceStyle != UserInterfaceStyle::Dark) {
            return Color::white();
        }
        const bool high = traits.accessibilityContrast == AccessibilityContrast::High;
        return Color(235 / 255.f, 235 / 255.f, 245 / 255.f, high ? 0.38f : 0.3f);
    });
    return color;
}

namespace {
// The white level -getWhite:alpha: reports for a color: ColorSync's conversion to the extended gray
// space, the luminance of the ICC profile connection space (D50) encoded with the sRGB transfer
// function. The luminance row is sRGB's Bradford-adapted colorant matrix.
double extendedGrayWhite(const ipr::Color &color) {
    const auto linear = [](double value) {
        const double magnitude = std::abs(value);
        const double result =
            magnitude <= 0.04045 ? magnitude / 12.92 : std::pow((magnitude + 0.055) / 1.055, 2.4);
        return std::copysign(result, value);
    };
    const double luminance =
        0.2225045 * linear(color.red) + 0.7168786 * linear(color.green) + 0.0606169 * linear(color.blue);
    const double magnitude = std::abs(luminance);
    const double white =
        magnitude <= 0.0031308 ? magnitude * 12.92 : 1.055 * std::pow(magnitude, 1 / 2.4) - 0.055;
    return std::copysign(white, luminance);
}
} // namespace

Color disabledColorForColor(const Color &color) {
    return Color::dynamic([color](const TraitCollection &traits) {
        const auto components = color.components(traits);
        const bool dark = traits.userInterfaceStyle == UserInterfaceStyle::Dark;
        double white = extendedGrayWhite(components);
        if (!dark && white > 0.6) {
            white = 0.6;
        }
        return Color::withWhite(
            static_cast<float>(white), static_cast<float>((dark ? 0.35 : 0.45) * components.alpha)
        );
    });
}

Color disabledColor() {
    static const Color color = disabledColorForColor(Color::tintColor());
    return color;
}
} // namespace uiui::detail
