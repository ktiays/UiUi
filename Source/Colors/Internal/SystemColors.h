//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Color.h"
#include <array>
#include <cstdint>

namespace uiui::detail {
enum class SystemColor : uint8_t {
    SystemRed,
    SystemOrange,
    SystemYellow,
    SystemGreen,
    SystemMint,
    SystemTeal,
    SystemCyan,
    SystemBlue,
    SystemIndigo,
    SystemPurple,
    SystemPink,
    SystemBrown,
    SystemGray,
    SystemGray2,
    SystemGray3,
    SystemGray4,
    SystemGray5,
    SystemGray6,
    Label,
    SecondaryLabel,
    TertiaryLabel,
    QuaternaryLabel,
    Link,
    PlaceholderText,
    Separator,
    OpaqueSeparator,
    SystemBackground,
    SecondarySystemBackground,
    TertiarySystemBackground,
    SystemGroupedBackground,
    SecondarySystemGroupedBackground,
    TertiarySystemGroupedBackground,
    SystemFill,
    SecondarySystemFill,
    TertiarySystemFill,
    QuaternarySystemFill,
};

// Variants in the order (style Light, Dark) x (contrast Normal, High) x (level Base, Elevated):
// index = 4 * dark + 2 * highContrast + elevated.
using SystemColorVariants = std::array<ipr::Color, 8>;

const SystemColorVariants &systemColorVariants(SystemColor color);
} // namespace uiui::detail
