//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Text/Font/Font.h"
#include "Source/Text/Font/Internal/TextStyleTable.h"
#include <algorithm>
#include <cmath>

namespace uiui {
Font::Font() : font_(typeset::Font::system(labelFontSize)) {}

Font::Font(typeset::Font font) : font_(std::move(font)) {}

Font Font::systemFont(double pointSize, FontWeight weight) {
    return Font(typeset::Font::system(pointSize, weight));
}

// UIKit's boldSystemFontOfSize: returns the semibold face.
Font Font::boldSystemFont(double pointSize) {
    return systemFont(pointSize, FontWeight::Semibold);
}

Font Font::italicSystemFont(double pointSize) {
    return Font(typeset::Font::system(pointSize).withItalic());
}

std::optional<Font> Font::named(std::string_view fontName, double pointSize) {
    auto font = typeset::Font::named(fontName, pointSize);
    if (!font) {
        return std::nullopt;
    }
    return Font(std::move(*font));
}

namespace {
// Bold Text steps a text style's weight up: regular to semibold, semibold to heavy, bold to black.
FontWeight legibleWeight(FontWeight weight, LegibilityWeight legibility) {
    if (legibility != LegibilityWeight::Bold) {
        return weight;
    }
    switch (weight) {
        case FontWeight::Regular:
            return FontWeight::Semibold;
        case FontWeight::Semibold:
            return FontWeight::Heavy;
        case FontWeight::Bold:
            return FontWeight::Black;
        default:
            return weight;
    }
}

double roundToPixel(double value, double scale) {
    return scale > 0 ? std::round(value * scale) / scale : value;
}
} // namespace

// The system font at the style's size and weight, with the leading that gives the style's line
// spacing (UIFont's lineHeight + leading); the leading may be negative.
Font Font::preferredFont(FontTextStyle style, const TraitCollection &traits) {
    const auto entry = detail::font::textStyleFont(style, traits.preferredContentSizeCategory);
    auto system =
        typeset::Font::system(entry.pointSize, legibleWeight(entry.weight, traits.legibilityWeight));
    Font font(system.withLeading(entry.lineSpacing - system.lineHeight()));
    font.textStyle_ = style;
    font.preferred_ = true;
    return font;
}

Font Font::fontAdjustedForContentSizeCategory(const TraitCollection &traits) const {
    if (preferred_ && textStyle_) {
        auto font = preferredFont(*textStyle_, traits);
        if (font.weight() != weight()) {
            font.font_ = font.font_.withWeight(weight());
        }
        font = font_.isItalic() ? font.withItalic() : font;
        return tightLeading_ ? font.withTightLeading() : font;
    }
    if (scaling_) {
        const auto base = withSize(scaling_->basePointSize);
        return FontMetrics(scaling_->style).scaledFont(base, traits, scaling_->maximumPointSize);
    }
    return *this;
}

// A resized font no longer follows a text style.
Font Font::withSize(double pointSize) const {
    return Font(font_.withSize(pointSize));
}

Font Font::withWeight(FontWeight weight) const {
    Font font = *this;
    font.font_ = font_.withWeight(weight);
    return font;
}

Font Font::withItalic() const {
    Font font = *this;
    font.font_ = font_.withItalic();
    return font;
}

Font Font::withTightLeading() const {
    if (tightLeading_) {
        return *this;
    }
    Font font = *this;
    font.font_ = font_.withLeading(font_.leading() - 2);
    font.tightLeading_ = true;
    return font;
}

// Scales value by the ratio of the font's body leading to the text style's default-category leading
// (2 points less for tight-leading styles).
double Font::scaledValueForValue(double value) const {
    // Only preferred fonts are modelled; UIKit also scales FontMetrics-scaled fonts.
    if (!textStyle_ || !preferred_) {
        return value;
    }
    const double tightening = tightLeading_ ? 2 : 0;
    const double designed =
        detail::font::textStyleFont(*textStyle_, ContentSizeCategory::Large).lineSpacing - tightening;
    const double current = font_.lineHeight() + font_.leading();
    return designed > 0 ? value * current / designed : value;
}

bool Font::operator==(const Font &other) const {
    return font_ == other.font_ && textStyle_ == other.textStyle_ && scaling_ == other.scaling_ &&
           preferred_ == other.preferred_ && tightLeading_ == other.tightLeading_;
}

Font FontMetrics::scaledFont(
    const Font &font, const TraitCollection &traits, std::optional<double> maximumPointSize
) const {
    // The unrounded value rounded to a whole point, as scaledFontForFont:.
    const double base = font.scaling_ ? font.scaling_->basePointSize : font.pointSize();
    const auto designed = detail::font::textStyleFont(style_, ContentSizeCategory::Large).lineSpacing;
    const auto current = detail::font::textStyleFont(style_, traits.preferredContentSizeCategory).lineSpacing;
    double size = std::round(base * current / designed);
    if (maximumPointSize && *maximumPointSize > 0) {
        size = std::min(size, *maximumPointSize);
    }
    Font scaled(font.font_.withSize(size));
    scaled.textStyle_ = style_;
    scaled.scaling_ = Font::Scaling{style_, base, maximumPointSize};
    return scaled;
}

// UIKit scales along the style's line spacing, not its point size, and rounds to the pixel.
double FontMetrics::scaledValue(double value, const TraitCollection &traits) const {
    const auto designed = detail::font::textStyleFont(style_, ContentSizeCategory::Large).lineSpacing;
    const auto current = detail::font::textStyleFont(style_, traits.preferredContentSizeCategory).lineSpacing;
    return roundToPixel(value * current / designed, traits.displayScale);
}
} // namespace uiui
