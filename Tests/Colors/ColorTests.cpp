//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Colors/Color.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace uiui;

void require(bool condition, const std::string &message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

TraitCollection traits(UserInterfaceStyle style, AccessibilityContrast contrast, UserInterfaceLevel level) {
    TraitCollection result;
    result.userInterfaceStyle = style;
    result.accessibilityContrast = contrast;
    result.userInterfaceLevel = level;
    return result;
}

const TraitCollection light =
    traits(UserInterfaceStyle::Light, AccessibilityContrast::Normal, UserInterfaceLevel::Base);
const TraitCollection dark =
    traits(UserInterfaceStyle::Dark, AccessibilityContrast::Normal, UserInterfaceLevel::Base);
const TraitCollection lightHigh =
    traits(UserInterfaceStyle::Light, AccessibilityContrast::High, UserInterfaceLevel::Base);
const TraitCollection darkHigh =
    traits(UserInterfaceStyle::Dark, AccessibilityContrast::High, UserInterfaceLevel::Base);
const TraitCollection darkElevated =
    traits(UserInterfaceStyle::Dark, AccessibilityContrast::Normal, UserInterfaceLevel::Elevated);

void requireComponents(ipr::Color color, int red, int green, int blue, float alpha, const std::string &name) {
    const auto matches = [](float value, float expected) { return std::abs(value - expected) < 1e-6f; };
    require(
        matches(color.red, red / 255.f) && matches(color.green, green / 255.f) &&
            matches(color.blue, blue / 255.f) && matches(color.alpha, alpha),
        name + " mismatch: " + std::to_string(color.red * 255) + ", " +
            std::to_string(color.green * 255) + ", " + std::to_string(color.blue * 255) + ", " +
            std::to_string(color.alpha)
    );
}

void traitCollections() {
    TraitCollection base = light;
    base.displayScale = 2;
    TraitCollection overrides;
    overrides.userInterfaceStyle = UserInterfaceStyle::Dark;
    const auto applied = base.applying(overrides);
    require(
        applied.userInterfaceStyle == UserInterfaceStyle::Dark &&
            applied.accessibilityContrast == AccessibilityContrast::Normal &&
            applied.userInterfaceLevel == UserInterfaceLevel::Base && applied.displayScale == 2,
        "Unspecified overrides must keep the inherited traits"
    );
    require(base.applying({}) == base, "Empty overrides changed the traits");
    require(
        !TraitCollection{}.hasDifferentColorAppearance(light), "Unspecified traits must resolve as light"
    );
    require(light.hasDifferentColorAppearance(dark), "Style must change the color appearance");
    require(light.hasDifferentColorAppearance(lightHigh), "Contrast must change the color appearance");
    require(dark.hasDifferentColorAppearance(darkElevated), "Level must change the color appearance");
    require(!light.hasDifferentColorAppearance(base), "Display scale does not change colors");
}

void fixedColors() {
    const Color color(0.25f, 0.5f, 0.75f, 0.5f);
    require(!color.isDynamic(), "Component colors are fixed");
    require(color.components() == ipr::Color{0.25f, 0.5f, 0.75f, 0.5f}, "Components were not kept");
    require(color.resolvedColor(dark) == color, "A fixed color must resolve to itself");
    require(Color() == Color::clear() && Color::clear().components().alpha == 0, "Default color is clear");
    require(Color::withWhite(0.5f) == Color::gray(), "gray is white 0.5");
    require(Color::darkGray().components().red == 1.f / 3, "darkGray is white 1/3");
    require(Color::orange().components() == ipr::Color{1, 0.5f, 0, 1}, "orange differs from UIKit");
    require(Color::lightText().components() == ipr::Color{1, 1, 1, 0.6f}, "lightText differs from UIKit");
    require(color.withAlphaComponent(1).components().alpha == 1, "Alpha was not replaced");
    require(Color(ipr::Color{1, 0, 0, 1}) == Color::red(), "Equal components must compare equal");
}

void systemColors() {
    requireComponents(Color::tintColor().components(darkHigh), 92, 184, 255, 1, "tintColor is systemBlue");
    require(
        Color::groupTableViewBackground().components(dark) ==
            Color::systemGroupedBackground().components(dark),
        "groupTableViewBackground is systemGroupedBackground"
    );
    requireComponents(Color::underPageBackground().components(dark), 181, 183, 189, 1, "underPageBackground");
    requireComponents(Color::systemBlue().components(light), 0, 136, 255, 1, "systemBlue light");
    requireComponents(Color::systemBlue().components(dark), 0, 145, 255, 1, "systemBlue dark");
    requireComponents(Color::systemBlue().components(lightHigh), 30, 110, 244, 1, "systemBlue light high");
    requireComponents(Color::systemBlue().components(darkHigh), 92, 184, 255, 1, "systemBlue dark high");
    requireComponents(Color::systemRed().components(light), 255, 56, 60, 1, "systemRed light");
    requireComponents(Color::label().components(light), 0, 0, 0, 1, "label light");
    requireComponents(Color::label().components(dark), 255, 255, 255, 1, "label dark");
    requireComponents(Color::secondaryLabel().components(light), 60, 60, 67, 0.6f, "secondaryLabel light");
    requireComponents(Color::secondaryLabel().components(dark), 235, 235, 245, 0.6f, "secondaryLabel dark");
    requireComponents(
        Color::tertiaryLabel().components(light), 60, 60, 67, 76 / 255.f, "tertiaryLabel light"
    );
    requireComponents(Color::separator().components(dark), 84, 84, 88, 0.5f, "separator dark");
    requireComponents(Color::systemBackground().components(dark), 0, 0, 0, 1, "systemBackground dark");
    requireComponents(
        Color::systemBackground().components(darkElevated), 28, 28, 30, 1, "systemBackground dark elevated"
    );
    requireComponents(
        Color::secondarySystemGroupedBackground().components(darkElevated),
        44,
        44,
        46,
        1,
        "secondarySystemGroupedBackground dark elevated"
    );
    requireComponents(
        Color::tertiarySystemFill().components(light), 118, 118, 128, 0.12f, "tertiarySystemFill"
    );
    requireComponents(Color::systemGray6().components(dark), 28, 28, 30, 1, "systemGray6 dark");
    require(
        Color::systemBackground().components(TraitCollection{}) ==
            Color::systemBackground().components(light),
        "Unspecified traits must resolve the light, normal, base variant"
    );

    const std::vector<Color> all{
        Color::systemRed(),
        Color::systemOrange(),
        Color::systemYellow(),
        Color::systemGreen(),
        Color::systemMint(),
        Color::systemTeal(),
        Color::systemCyan(),
        Color::systemBlue(),
        Color::systemIndigo(),
        Color::systemPurple(),
        Color::systemPink(),
        Color::systemBrown(),
        Color::systemGray(),
        Color::systemGray2(),
        Color::systemGray3(),
        Color::systemGray4(),
        Color::systemGray5(),
        Color::systemGray6(),
        Color::label(),
        Color::secondaryLabel(),
        Color::tertiaryLabel(),
        Color::quaternaryLabel(),
        Color::link(),
        Color::placeholderText(),
        Color::separator(),
        Color::opaqueSeparator(),
        Color::systemBackground(),
        Color::secondarySystemBackground(),
        Color::tertiarySystemBackground(),
        Color::systemGroupedBackground(),
        Color::secondarySystemGroupedBackground(),
        Color::tertiarySystemGroupedBackground(),
        Color::systemFill(),
        Color::secondarySystemFill(),
        Color::tertiarySystemFill(),
        Color::quaternarySystemFill(),
    };
    for (size_t index = 0; index < all.size(); ++index) {
        require(all[index].isDynamic(), "System colors are dynamic");
        for (size_t other = 0; other < all.size(); ++other) {
            require((all[index] == all[other]) == (index == other), "System colors must compare by identity");
        }
        for (const auto style : {UserInterfaceStyle::Light, UserInterfaceStyle::Dark}) {
            for (const auto contrast : {AccessibilityContrast::Normal, AccessibilityContrast::High}) {
                for (const auto level : {UserInterfaceLevel::Base, UserInterfaceLevel::Elevated}) {
                    const auto color = all[index].components(traits(style, contrast, level));
                    for (const float channel : {color.red, color.green, color.blue, color.alpha}) {
                        require(channel >= 0 && channel <= 1, "A system color component is out of range");
                    }
                }
            }
        }
    }
    require(Color::label() == Color::label(), "Each call must return the same system color");
    require(Color::label().resolvedColor(dark) == Color::white(), "A resolved system color must be fixed");
}

void dynamicColors() {
    int calls = 0;
    const auto adaptive = Color::dynamic([&](const TraitCollection &traits) {
        ++calls;
        return traits.userInterfaceStyle == UserInterfaceStyle::Dark ? Color::white() : Color::black();
    });
    require(adaptive.isDynamic() && calls == 0, "Providers must run only on resolution");
    require(adaptive.components(dark) == Color::white().components(), "Provider result for dark");
    require(adaptive.components() == Color::black().components(), "Unspecified traits must resolve as light");
    require(calls == 2, "Each resolution calls the provider once");
    const auto copy = adaptive;
    require(copy == adaptive, "Copies share the provider");
    require(
        adaptive != Color::dynamic([](const TraitCollection &) { return Color::black(); }),
        "Distinct providers must not compare equal"
    );
    require(adaptive != Color::black(), "A dynamic color never equals a fixed one");

    const auto nested = Color::dynamic([](const TraitCollection &) { return Color::systemBlue(); });
    require(
        nested.components(darkHigh) == Color::systemBlue().components(darkHigh),
        "A provider's dynamic result must resolve with the same traits"
    );

    const auto translucent = Color::label().withAlphaComponent(0.25f);
    require(translucent.isDynamic(), "Replacing the alpha must keep a color dynamic");
    require(
        translucent.components(dark) == ipr::Color{1, 1, 1, 0.25f}, "Alpha must apply to each resolution"
    );
    require(
        translucent == Color::label().withAlphaComponent(0.25f) &&
            translucent != Color::label().withAlphaComponent(0.5f),
        "Alpha copies compare their base and alpha"
    );
    bool rejected = false;
    try {
        Color::dynamic({});
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    require(rejected, "A dynamic color requires a provider");
}
} // namespace

int main() {
    try {
        traitCollections();
        fixedColors();
        systemColors();
        dynamicColors();
        std::cout << "UiUi color tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
