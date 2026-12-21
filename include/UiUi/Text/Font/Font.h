//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Traits/TraitCollection.h"
#include "Typeset/Font.h"
#include <optional>
#include <string>
#include <string_view>

namespace uiui {
using FontWeight = typeset::FontWeight;

// The semantic text styles of Dynamic Type, as UIFontTextStyle.
enum class FontTextStyle {
    ExtraLargeTitle,
    ExtraLargeTitle2,
    LargeTitle,
    Title1,
    Title2,
    Title3,
    Headline,
    Subheadline,
    Body,
    Callout,
    Footnote,
    Caption1,
    Caption2
};

// A font, as UIFont: a Typeset font plus what UIKit keeps in the font descriptor to follow Dynamic
// Type, namely the text style a preferred font came from or the text style a FontMetrics scaled it
// with. Copies share the platform font.
class Font {
    public:
    // The system font at the label size, 17 points.
    Font();

    explicit Font(typeset::Font font);

    static Font systemFont(double pointSize, FontWeight weight = FontWeight::Regular);

    // The semibold system font, as UIKit's boldSystemFontOfSize: returns.
    static Font boldSystemFont(double pointSize);

    static Font italicSystemFont(double pointSize);

    // A face by PostScript name, or nothing when the platform has none.
    static std::optional<Font> named(std::string_view fontName, double pointSize);

    // The font of a text style at the traits' preferred content size category (Large when
    // unspecified), with the style's line spacing and, under Bold Text, a heavier weight, as
    // preferredFontForTextStyle:compatibleWithTraitCollection:.
    static Font preferredFont(FontTextStyle style, const TraitCollection &traits = {});

    // UIFont.labelFontSize, buttonFontSize, systemFontSize and smallSystemFontSize.
    static constexpr double labelFontSize = 17;
    static constexpr double buttonFontSize = 18;
    static constexpr double systemFontSize = 14;
    static constexpr double smallSystemFontSize = 12;

    // The text style this font follows: that of a preferred font, or the style of the FontMetrics
    // that scaled it.
    const std::optional<FontTextStyle> &textStyle() const {
        return textStyle_;
    }

    // This font for another content size category: a preferred font is looked up again and a
    // scaled font is scaled again; any other font is returned unchanged. Labels use it when they
    // adjust their font for the content size category.
    Font fontAdjustedForContentSizeCategory(const TraitCollection &traits) const;

    Font withSize(double pointSize) const;

    Font withWeight(FontWeight weight) const;

    Font withItalic() const;

    // The font with lines 2 points closer together, as UIFontDescriptorTraitTightLeading. A preferred
    // font keeps it when it follows the content size category.
    Font withTightLeading() const;

    bool hasTightLeading() const {
        return tightLeading_;
    }

    double scaledValueForValue(double value) const;

    double pointSize() const {
        return font_.pointSize();
    }

    FontWeight weight() const {
        return font_.weight();
    }

    std::string familyName() const {
        return font_.familyName();
    }

    std::string fontName() const {
        return font_.postScriptName();
    }

    double ascender() const {
        return font_.ascender();
    }

    double descender() const {
        return font_.descender();
    }

    double leading() const {
        return font_.leading();
    }

    double capHeight() const {
        return font_.capHeight();
    }

    double xHeight() const {
        return font_.xHeight();
    }

    double lineHeight() const {
        return font_.lineHeight();
    }

    const typeset::Font &typesetFont() const {
        return font_;
    }

    bool operator==(const Font &other) const;

    private:
    friend class FontMetrics;

    // How a scaled font was made, so it can be scaled again for another category.
    struct Scaling {
        FontTextStyle style;
        double basePointSize;
        std::optional<double> maximumPointSize;

        bool operator==(const Scaling &) const = default;
    };

    typeset::Font font_;
    std::optional<FontTextStyle> textStyle_;
    std::optional<Scaling> scaling_;
    bool preferred_ = false;
    bool tightLeading_ = false;
};

// Scales fonts and values for Dynamic Type along a text style's curve, as UIFontMetrics.
class FontMetrics {
    public:
    explicit FontMetrics(FontTextStyle style = FontTextStyle::Body) : style_(style) {}

    // The metrics of the body style, UIFontMetrics.defaultMetrics.
    static FontMetrics defaultMetrics() {
        return FontMetrics(FontTextStyle::Body);
    }

    FontTextStyle textStyle() const {
        return style_;
    }

    // A font designed for the Large category, scaled for the traits' category to a whole point
    // size and limited to the maximum point size when one is given.
    Font scaledFont(
        const Font &font,
        const TraitCollection &traits = {},
        std::optional<double> maximumPointSize = std::nullopt
    ) const;

    // A length designed for the Large category, scaled for the traits' category along the style's
    // line spacing and rounded to the traits' pixels.
    double scaledValue(double value, const TraitCollection &traits = {}) const;

    private:
    FontTextStyle style_;
};
} // namespace uiui
