//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <optional>

namespace uiui {
// Light or dark appearance, as UIUserInterfaceStyle. Unspecified resolves as Light.
enum class UserInterfaceStyle { Unspecified, Light, Dark };

// Visual level of content, as UIUserInterfaceLevel. Elevated content, such as a presented menu,
// draws its backgrounds lighter in the dark appearance. Unspecified resolves as Base.
enum class UserInterfaceLevel { Unspecified, Base, Elevated };

// Contrast setting, as UIAccessibilityContrast. Unspecified resolves as Normal.
enum class AccessibilityContrast { Unspecified, Normal, High };

// The width or height class of the space a view has, as UIUserInterfaceSizeClass.
enum class UserInterfaceSizeClass { Unspecified, Compact, Regular };

// The kind of device the interface is designed for, as UIUserInterfaceIdiom.
enum class UserInterfaceIdiom { Unspecified, Phone, Pad, Mac };

// The size of text the person prefers, as UIContentSizeCategory, ordered from the smallest to the
// largest. Unspecified resolves as Large, the default size.
enum class ContentSizeCategory {
    Unspecified,
    ExtraSmall,
    Small,
    Medium,
    Large,
    ExtraLarge,
    ExtraExtraLarge,
    ExtraExtraExtraLarge,
    AccessibilityMedium,
    AccessibilityLarge,
    AccessibilityExtraLarge,
    AccessibilityExtraExtraLarge,
    AccessibilityExtraExtraExtraLarge
};

// Whether the person asked for bolder text, as UILegibilityWeight. Unspecified resolves as Regular.
enum class LegibilityWeight { Unspecified, Regular, Bold };

// The horizontal direction of the interface, as UITraitEnvironmentLayoutDirection. Hosts supply the
// application's direction; Unspecified resolves as LeftToRight.
enum class TraitEnvironmentLayoutDirection { Unspecified, LeftToRight, RightToLeft };

enum class UserInterfaceVibrancy { Unspecified = -1, None = 0, Vibrant = 1 };

enum class UserInterfaceRenderingMode { Unspecified = 0, Standard = 1, Materials = 2 };

enum class MonochromaticTreatment { None = 0, TintColor = 1, VibrantColorMatrix = 2 };

// The column of a split view controller a controller's environment belongs to. Its raw values are UIKit's:
// an expanded split view gives its primary column 1 and its secondary column 4, and a collapsed one gives
// every column 0. The triple-column primary (2), the supplementary (3) and the inspector (5) columns are
// not modeled.
enum class SplitViewControllerContext { None = 0, Primary = 1, Secondary = 4 };

// UIContentSizeCategoryIsAccessibilityCategory.
bool isAccessibilityCategory(ContentSizeCategory category);

// The environment dynamic colors, fonts and layouts resolve against, as UITraitCollection. Hosts supply the
// traits of their surface to the window scene; windows, views and view controllers inherit them and may
// override individual traits. A trait left Unspecified (a display scale of 0) is not set.
struct TraitCollection {
    UserInterfaceStyle userInterfaceStyle = UserInterfaceStyle::Unspecified;
    UserInterfaceLevel userInterfaceLevel = UserInterfaceLevel::Unspecified;
    AccessibilityContrast accessibilityContrast = AccessibilityContrast::Unspecified;
    double displayScale = 0;
    UserInterfaceSizeClass horizontalSizeClass = UserInterfaceSizeClass::Unspecified;
    UserInterfaceSizeClass verticalSizeClass = UserInterfaceSizeClass::Unspecified;
    UserInterfaceIdiom userInterfaceIdiom = UserInterfaceIdiom::Unspecified;
    ContentSizeCategory preferredContentSizeCategory = ContentSizeCategory::Unspecified;
    LegibilityWeight legibilityWeight = LegibilityWeight::Unspecified;
    TraitEnvironmentLayoutDirection layoutDirection = TraitEnvironmentLayoutDirection::Unspecified;
    UserInterfaceVibrancy vibrancy = UserInterfaceVibrancy::Unspecified;
    UserInterfaceRenderingMode userInterfaceRenderingMode = UserInterfaceRenderingMode::Unspecified;
    // The treatment content in a container suggests to its labels and images. Its default value, -1, is
    // nullopt here; it affects no color appearance.
    std::optional<MonochromaticTreatment> suggestedMonochromaticTreatment;
    // Unset outside a split view controller; a collapsed split view sets None.
    std::optional<SplitViewControllerContext> splitViewControllerContext;

    // The specified traits of `overrides` replace this collection's values.
    TraitCollection applying(const TraitCollection &overrides) const;

    // True when a dynamic color may resolve differently in `other`: the traits that select
    // color variants differ once unspecified values are resolved.
    bool hasDifferentColorAppearance(const TraitCollection &other) const;

    bool operator==(const TraitCollection &) const = default;
};
} // namespace uiui
