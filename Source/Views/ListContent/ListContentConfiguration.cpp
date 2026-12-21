//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/ListContent/ListContentConfiguration.h"
#include "Source/Views/CollectionViewList/Internal/ListLayoutSection.h"
#include "UiUi/Views/ListContent/ListContentView.h"

namespace uiui {
namespace {
ListContentTextProperties makeTextProperties(Font font, Color color, size_t lines = 0) {
    ListContentTextProperties properties;
    properties.font = std::move(font);
    properties.color = std::move(color);
    properties.numberOfLines = lines;
    return properties;
}

ListContentTextProperties sidebarText(Font font, Color color) {
    auto properties = makeTextProperties(std::move(font), std::move(color), 1);
    properties.adjustsFontSizeToFitWidth = true;
    properties.minimumScaleFactor = 0.9;
    return properties;
}

Font style(FontTextStyle textStyle) {
    return Font::preferredFont(textStyle);
}
} // namespace

// Default list content configurations.
ListContentConfiguration ListContentConfiguration::cell() {
    ListContentConfiguration configuration;
    configuration.directionalLayoutMargins = {15, 16, 15, 8};
    configuration.textProperties = makeTextProperties(style(FontTextStyle::Body), Color::label());
    configuration.secondaryTextProperties =
        makeTextProperties(style(FontTextStyle::Subheadline), Color::secondaryLabel());
    configuration.minimumHeightStyle_ = MinimumHeight::Row;
    return configuration;
}

ListContentConfiguration ListContentConfiguration::subtitleCell() {
    auto configuration = cell();
    configuration.textToSecondaryTextVerticalPadding = 0;
    return configuration;
}

ListContentConfiguration ListContentConfiguration::valueCell() {
    auto configuration = cell();
    configuration.secondaryTextProperties =
        makeTextProperties(style(FontTextStyle::Body), Color::secondaryLabel());
    configuration.prefersSideBySideTextAndSecondaryText = true;
    return configuration;
}

ListContentConfiguration ListContentConfiguration::sidebarCell() {
    ListContentConfiguration configuration;
    configuration.directionalLayoutMargins = {11, 8, 11, 8};
    configuration.imageToTextPadding = 10;
    configuration.textProperties = sidebarText(style(FontTextStyle::Body), Color::label());
    configuration.secondaryTextProperties =
        sidebarText(style(FontTextStyle::Footnote), Color::secondaryLabel());
    configuration.minimumHeightStyle_ = MinimumHeight::SidebarRow;
    return configuration;
}

ListContentConfiguration ListContentConfiguration::sidebarSubtitleCell() {
    auto configuration = sidebarCell();
    configuration.directionalLayoutMargins = {4, 8, 4, 8};
    configuration.textToSecondaryTextVerticalPadding = 0;
    return configuration;
}

ListContentConfiguration ListContentConfiguration::accompaniedSidebarCell() {
    return sidebarCell();
}

ListContentConfiguration ListContentConfiguration::accompaniedSidebarSubtitleCell() {
    return sidebarSubtitleCell();
}

ListContentConfiguration ListContentConfiguration::header() {
    ListContentConfiguration configuration;
    configuration.directionalLayoutMargins = {10, 8, 10, 8};
    configuration.textProperties =
        makeTextProperties(style(FontTextStyle::Headline), Color::secondaryLabel());
    configuration.secondaryTextProperties = configuration.textProperties;
    return configuration;
}

ListContentConfiguration ListContentConfiguration::footer() {
    ListContentConfiguration configuration;
    configuration.directionalLayoutMargins = {8, 8, 6, 8};
    configuration.textProperties =
        makeTextProperties(style(FontTextStyle::Footnote).withTightLeading(), Color::secondaryLabel());
    configuration.secondaryTextProperties = configuration.textProperties;
    return configuration;
}

ListContentConfiguration ListContentConfiguration::plainHeader() {
    return header();
}

ListContentConfiguration ListContentConfiguration::plainFooter() {
    return footer();
}

ListContentConfiguration ListContentConfiguration::groupedHeader() {
    return header();
}

ListContentConfiguration ListContentConfiguration::groupedFooter() {
    return footer();
}

ListContentConfiguration ListContentConfiguration::sidebarHeader() {
    auto configuration = sidebarCell();
    configuration.textProperties =
        sidebarText(style(FontTextStyle::Body).withWeight(FontWeight::Medium), Color::secondaryLabel());
    configuration.minimumHeightStyle_ = MinimumHeight::None;
    return configuration;
}

ListContentConfiguration ListContentConfiguration::prominentInsetGroupedHeader() {
    ListContentConfiguration configuration;
    configuration.directionalLayoutMargins = {10, 3, 10, 3};
    configuration.textProperties =
        makeTextProperties(style(FontTextStyle::Title3).withWeight(FontWeight::Semibold), Color::label());
    configuration.secondaryTextProperties =
        makeTextProperties(style(FontTextStyle::Subheadline), Color::secondaryLabel());
    return configuration;
}

ListContentConfiguration ListContentConfiguration::extraProminentInsetGroupedHeader() {
    auto configuration = prominentInsetGroupedHeader();
    configuration.textProperties.font = style(FontTextStyle::Title2).withWeight(FontWeight::Bold);
    return configuration;
}

double ListContentConfiguration::minimumHeight(const TraitCollection &traits) const {
    switch (minimumHeightStyle_) {
        case MinimumHeight::None:
            return 0;
        case MinimumHeight::Row:
            return detail::list::defaultRowHeight(CollectionLayoutListAppearance::InsetGrouped, traits);
        case MinimumHeight::SidebarRow:
            return detail::list::defaultRowHeight(CollectionLayoutListAppearance::Sidebar, traits);
    }
    return 0;
}

std::shared_ptr<View> ListContentConfiguration::makeContentView() const {
    auto view = std::make_shared<ListContentView>(*this);
    view->setConfiguration(std::make_shared<ListContentConfiguration>(*this));
    return view;
}

std::shared_ptr<const ContentConfiguration>
ListContentConfiguration::updated(const CellConfigurationState &) const {
    return std::make_shared<ListContentConfiguration>(*this);
}
} // namespace uiui
