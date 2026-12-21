//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Images/Image.h"
#include "UiUi/Images/ImageConfiguration.h"
#include "UiUi/Text/AttributedString/AttributedString.h"
#include "UiUi/Views/ContentConfiguration/ContentConfiguration.h"
#include "UiUi/Views/View/Axis.h"
#include "UiUi/Views/View/EdgeInsets.h"
#include <optional>
#include <string>

namespace uiui {
// How a list content view draws a text, as UIListContentConfiguration.TextProperties.
struct ListContentTextProperties {
    Font font;
    Color color = Color::label();
    TextAlignment alignment = TextAlignment::Natural;
    LineBreakMode lineBreakMode = LineBreakMode::TruncatingTail;
    // Zero shows as many lines as the text needs.
    size_t numberOfLines = 0;
    bool adjustsFontSizeToFitWidth = false;
    double minimumScaleFactor = 0;
};

// How a list content view draws its image, as UIListContentConfiguration.ImageProperties.
struct ListContentImageProperties {
    // Symbol images take the configuration; unset uses the body style at the large scale.
    std::optional<ImageSymbolConfiguration> preferredSymbolConfiguration;
    // Template images draw in it; unset uses the tint color.
    std::optional<Color> tintColor;
    double cornerRadius = 0;
    // A zero dimension leaves the image's own size.
    ipr::Size maximumSize;
    // The space the image occupies at least, so rows with different images align their text.
    ipr::Size reservedLayoutSize;
};

// The content of a list cell, header or footer, mirroring UIListContentConfiguration: an image, a primary
// text and a secondary text, laid out by a ListContentView. The class methods return standard styles with
// UIKit-aligned fonts, colors and margins.
class ListContentConfiguration final : public ContentConfiguration {
    public:
    static ListContentConfiguration cell();

    static ListContentConfiguration subtitleCell();

    // The secondary text trails the text on the same line when both fit.
    static ListContentConfiguration valueCell();

    static ListContentConfiguration sidebarCell();

    static ListContentConfiguration sidebarSubtitleCell();

    static ListContentConfiguration accompaniedSidebarCell();

    static ListContentConfiguration accompaniedSidebarSubtitleCell();

    static ListContentConfiguration header();

    static ListContentConfiguration footer();

    static ListContentConfiguration plainHeader();

    static ListContentConfiguration plainFooter();

    static ListContentConfiguration groupedHeader();

    static ListContentConfiguration groupedFooter();

    static ListContentConfiguration sidebarHeader();

    static ListContentConfiguration prominentInsetGroupedHeader();

    static ListContentConfiguration extraProminentInsetGroupedHeader();

    std::shared_ptr<const Image> image;
    std::optional<std::string> text;
    std::optional<AttributedString> attributedText;
    std::optional<std::string> secondaryText;
    std::optional<AttributedString> secondaryAttributedText;

    ListContentImageProperties imageProperties;
    ListContentTextProperties textProperties;
    ListContentTextProperties secondaryTextProperties;

    DirectionalEdgeInsets directionalLayoutMargins;
    // Axes on which the view's margins are at least its superview's (the cell's).
    Axis axesPreservingSuperviewLayoutMargins = Axis::Horizontal;
    double imageToTextPadding = 16;
    double textToSecondaryTextVerticalPadding = 4;
    double textToSecondaryTextHorizontalPadding = 8;
    bool prefersSideBySideTextAndSecondaryText = false;

    // Whether the content is at least a list row tall (_enforcesMinimumHeight), as the cell styles are.
    bool enforcesMinimumHeight() const {
        return minimumHeightStyle_ != MinimumHeight::None;
    }

    // The minimum height for the traits: the default list row height.
    double minimumHeight(const TraitCollection &traits) const;

    std::shared_ptr<View> makeContentView() const override;

    std::shared_ptr<const ContentConfiguration> updated(const CellConfigurationState &state) const override;

    private:
    enum class MinimumHeight { None, Row, SidebarRow };

    MinimumHeight minimumHeightStyle_ = MinimumHeight::None;
};
} // namespace uiui
