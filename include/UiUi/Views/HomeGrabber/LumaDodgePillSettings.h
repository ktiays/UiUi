//
//  Created by ktiays on 2026/11/15.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include "UiUi/Traits/TraitCollection.h"
#include <algorithm>

namespace uiui {

enum class LumaDodgePillStyle : int {
    None = 0,
    Thin = 1,
    Gray = 2,
    Black = 3,
    White = 4,
};

// MTLumaDodgePillBackgroundLuminance.
enum class LumaDodgePillBackgroundLuminance : int {
    Unknown = 0,
    Dark = 1,
    Light = 2,
};

// MTLumaDodgePillStyleSettings.
struct LumaDodgePillStyleSettings {
    double colorAddOpacity = 0.0;
    double lumaMapPlusColorOpacity = 0.0;
    double overlayBlendOpacity = 0.0;
    double blur = 0.0;
    double brightness = 0.0;
    double saturation = 1.0;

    bool operator==(const LumaDodgePillStyleSettings &) const = default;
};

// Luminance-dodging pill and home-grabber timing configuration.
struct LumaDodgePillSettings {
    double minWidth = 134.0;
    double maxWidth = 134.0;
    double height = 5.5;
    double edgeSpacing = 7.5;
    double colorAddWhiteness = 0.71;
    double brightLumaThreshold = 0.70;
    double darkLumaThreshold = 0.37;
    double initialLumaThreshold = 0.50;
    double edgeOutset = 10.0;
    double bounceDisplacement = 2.0;
    double bounceReboundDelay = 0.2;
    double autoHideDelay = 1.0;
    double hideDuration = 0.25;
    double unhideDuration = 0.5;
    double lumaResponseDuration = 0.5;
    double edgeProtectTransitionDuration = 0.25;

    LumaDodgePillStyleSettings noneSettings{0.0, 0.0, 0.0, 0.0, 0.0, 1.0};
    LumaDodgePillStyleSettings thinSettings{0.525, 0.31, 0.4, 10.0, 0.06, 1.15};
    LumaDodgePillStyleSettings graySettings{0.5, 1.0, 0.0, 10.0, 0.0, 1.0};
    LumaDodgePillStyleSettings blackSettings{0.0, 1.0, 0.0, 10.0, 0.0, 1.0};
    LumaDodgePillStyleSettings whiteSettings{1.0, 1.0, 0.0, 10.0, 0.0, 1.0};

    bool operator==(const LumaDodgePillSettings &) const = default;

    const LumaDodgePillStyleSettings &styleSettings(LumaDodgePillStyle style) const {
        switch (style) {
            case LumaDodgePillStyle::None:
                return noneSettings;
            case LumaDodgePillStyle::Thin:
                return thinSettings;
            case LumaDodgePillStyle::Gray:
                return graySettings;
            case LumaDodgePillStyle::Black:
                return blackSettings;
            case LumaDodgePillStyle::White:
                return whiteSettings;
        }
        return noneSettings;
    }

    // Selects Pad or Phone dimensions and pill width brackets from the idiom and reference screen bounds.
    static LumaDodgePillSettings settingsForIdiom(UserInterfaceIdiom idiom, ipr::Size referenceSize) {
        LumaDodgePillSettings settings;
        const double longSide = std::max(referenceSize.width, referenceSize.height);
        const double shortSide = std::min(referenceSize.width, referenceSize.height);
        if (idiom == UserInterfaceIdiom::Pad) {
            settings.height = 5.5;
            settings.edgeSpacing = 7.5;
            if (longSide > 1210.0) {
                settings.minWidth = 315.0;
                settings.maxWidth = 345.0;
            } else if (longSide > 1024.0) {
                settings.minWidth = 273.0;
                settings.maxWidth = 315.0;
            } else if (shortSide > 0.0 && longSide > 0.0) {
                settings.minWidth = shortSide * 0.3574;
                settings.maxWidth = longSide * 0.2571;
            }
        } else {
            settings.height = 5.0;
            settings.edgeSpacing = 8.0;
            if (shortSide > 0.0 && longSide > 0.0) {
                settings.minWidth = shortSide * 0.3574;
                settings.maxWidth = longSide * 0.2571;
            }
        }
        return settings;
    }
};

} // namespace uiui
