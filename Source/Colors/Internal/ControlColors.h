//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Colors/Color.h"

namespace uiui::detail {
Color controlForegroundColor();

// A dynamic color that resolves `color` with the traits and takes its white level, at most.6 outside the
// dark appearance, with the color's alpha scaled by.45, or.35 in the dark appearance.
Color disabledColorForColor(const Color &color);

// The disabled color derived from the default systemBlue tint across appearances.
Color disabledColor();
} // namespace uiui::detail
