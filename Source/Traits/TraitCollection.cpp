//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Traits/TraitCollection.h"

namespace uiui {
namespace {
bool isDark(const TraitCollection &traits) {
    return traits.userInterfaceStyle == UserInterfaceStyle::Dark;
}

bool isElevated(const TraitCollection &traits) {
    return traits.userInterfaceLevel == UserInterfaceLevel::Elevated;
}

bool isHighContrast(const TraitCollection &traits) {
    return traits.accessibilityContrast == AccessibilityContrast::High;
}
} // namespace

bool isAccessibilityCategory(ContentSizeCategory category) {
    return category >= ContentSizeCategory::AccessibilityMedium;
}

TraitCollection TraitCollection::applying(const TraitCollection &overrides) const {
    auto result = *this;
    if (overrides.userInterfaceStyle != UserInterfaceStyle::Unspecified) {
        result.userInterfaceStyle = overrides.userInterfaceStyle;
    }
    if (overrides.userInterfaceLevel != UserInterfaceLevel::Unspecified) {
        result.userInterfaceLevel = overrides.userInterfaceLevel;
    }
    if (overrides.accessibilityContrast != AccessibilityContrast::Unspecified) {
        result.accessibilityContrast = overrides.accessibilityContrast;
    }
    if (overrides.displayScale > 0) {
        result.displayScale = overrides.displayScale;
    }
    if (overrides.horizontalSizeClass != UserInterfaceSizeClass::Unspecified) {
        result.horizontalSizeClass = overrides.horizontalSizeClass;
    }
    if (overrides.verticalSizeClass != UserInterfaceSizeClass::Unspecified) {
        result.verticalSizeClass = overrides.verticalSizeClass;
    }
    if (overrides.userInterfaceIdiom != UserInterfaceIdiom::Unspecified) {
        result.userInterfaceIdiom = overrides.userInterfaceIdiom;
    }
    if (overrides.preferredContentSizeCategory != ContentSizeCategory::Unspecified) {
        result.preferredContentSizeCategory = overrides.preferredContentSizeCategory;
    }
    if (overrides.legibilityWeight != LegibilityWeight::Unspecified) {
        result.legibilityWeight = overrides.legibilityWeight;
    }
    if (overrides.layoutDirection != TraitEnvironmentLayoutDirection::Unspecified) {
        result.layoutDirection = overrides.layoutDirection;
    }
    if (overrides.vibrancy != UserInterfaceVibrancy::Unspecified) {
        result.vibrancy = overrides.vibrancy;
    }
    if (overrides.userInterfaceRenderingMode != UserInterfaceRenderingMode::Unspecified) {
        result.userInterfaceRenderingMode = overrides.userInterfaceRenderingMode;
    }
    if (overrides.glassTintAmount) {
        result.glassTintAmount = overrides.glassTintAmount;
    }
    if (overrides.suggestedMonochromaticTreatment) {
        result.suggestedMonochromaticTreatment = overrides.suggestedMonochromaticTreatment;
    }
    if (overrides.splitViewControllerContext) {
        result.splitViewControllerContext = overrides.splitViewControllerContext;
    }
    return result;
}

bool TraitCollection::hasDifferentColorAppearance(const TraitCollection &other) const {
    // Vibrancy and user interface rendering mode affect color appearance because a color may resolve
    // to a material in one configuration and a flat color in another.
    return isDark(*this) != isDark(other) || isElevated(*this) != isElevated(other) ||
           isHighContrast(*this) != isHighContrast(other) || vibrancy != other.vibrancy ||
           userInterfaceRenderingMode != other.userInterfaceRenderingMode;
}

bool TraitCollection::hasDifferentGlassAppearance(const TraitCollection &other) const {
    return userInterfaceStyle != other.userInterfaceStyle || displayScale != other.displayScale ||
           glassTintAmount != other.glassTintAmount;
}
} // namespace uiui
