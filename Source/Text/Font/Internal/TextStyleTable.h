//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Text/Font/Font.h"

namespace uiui::detail::font {
struct TextStyleFont {
    double pointSize;
    // The distance between baselines, UIFont's lineHeight + leading.
    double lineSpacing;
    FontWeight weight;
};

// The font of a text style at a content size category; Unspecified is Large. The weight is the
// regular legibility weight's.
TextStyleFont textStyleFont(FontTextStyle style, ContentSizeCategory category);
} // namespace uiui::detail::font
