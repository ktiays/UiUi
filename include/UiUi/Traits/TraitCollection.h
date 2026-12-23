//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <optional>

namespace uiui {
// Light or dark appearance. Unspecified resolves as Light.
enum class UserInterfaceStyle { Unspecified, Light, Dark };

// Visual elevation level of content. Elevated content, such as a presented menu, draws its
// backgrounds lighter in the dark appearance. Unspecified resolves as Base.
enum class UserInterfaceLevel { Unspecified, Base, Elevated };

// Contrast preference. Unspecified resolves as Normal.
enum class AccessibilityContrast { Unspecified, Normal, High };

// Horizontal or vertical size class of the space available to a view.
enum class UserInterfaceSizeClass { Unspecified, Compact, Regular };

// Device idiom that the interface is designed for.
enum class UserInterfaceIdiom { Unspecified, Phone, Pad, Mac };

// Preferred text size category, ordered from smallest to largest. Unspecified resolves as Large,
// the default size.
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

// Legibility weight preference for bolder text. Unspecified resolves as Regular.
enum class LegibilityWeight { Unspecified, Regular, Bold };

// Horizontal layout direction of the interface. Hosts supply the application's direction;
// Unspecified resolves as LeftToRight.
enum class TraitEnvironmentLayoutDirection { Unspecified, LeftToRight, RightToLeft };

enum class UserInterfaceVibrancy { Unspecified = -1, None = 0, Vibrant = 1 };

enum class UserInterfaceRenderingMode { Unspecified = 0, Standard = 1, Materials = 2 };

enum class MonochromaticTreatment { None = 0, TintColor = 1, VibrantColorMatrix = 2 };

// The split view controller column a controller's environment belongs to: an expanded split view
// assigns 1 to its primary column and 4 to its secondary column, while a collapsed split view
// assigns 0 to every column. Triple-column primary (2), supplementary (3), and inspector (5)
// columns are not modeled.
enum class SplitViewControllerContext { None = 0, Primary = 1, Secondary = 4 };

// Returns whether `category` is one of the larger accessibility content size categories.
bool isAccessibilityCategory(ContentSizeCategory category);

// The trait environment that dynamic colors, fonts, and layouts resolve against. Hosts supply the
// traits of their surface to the window scene; windows, views, and view controllers inherit them
// and may override individual traits. An Unspecified trait (or displayScale of 0) is treated as
// unset.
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
    // Where glass is between clear (0) and tinted (1): the Liquid Glass slider of iOS 27's and macOS 27's
    // settings. Unset resolves as 0.5, the slider's default and the look of systems without it.
    std::optional<double> glassTintAmount;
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

    // True when glass may resolve differently in `other`: its appearance, display scale or tint amount.
    bool hasDifferentGlassAppearance(const TraitCollection &other) const;

    bool operator==(const TraitCollection &) const = default;
};
} // namespace uiui
