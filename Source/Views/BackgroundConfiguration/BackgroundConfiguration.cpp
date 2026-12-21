//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/BackgroundConfiguration/BackgroundConfiguration.h"

namespace uiui {
BackgroundConfiguration BackgroundConfiguration::clear() {
    BackgroundConfiguration configuration(Style::Custom);
    configuration.backgroundColor = Color::clear();
    return configuration;
}

BackgroundConfiguration BackgroundConfiguration::listPlainCell() {
    return BackgroundConfiguration(Style::ListPlainCell).updated({});
}

BackgroundConfiguration BackgroundConfiguration::listPlainHeaderFooter() {
    return BackgroundConfiguration(Style::ListPlainHeaderFooter).updated({});
}

BackgroundConfiguration BackgroundConfiguration::listGroupedCell() {
    return BackgroundConfiguration(Style::ListGroupedCell).updated({});
}

BackgroundConfiguration BackgroundConfiguration::listGroupedHeaderFooter() {
    return BackgroundConfiguration(Style::ListGroupedHeaderFooter).updated({});
}

BackgroundConfiguration BackgroundConfiguration::listSidebarHeader() {
    return BackgroundConfiguration(Style::ListSidebarHeader).updated({});
}

BackgroundConfiguration BackgroundConfiguration::listSidebarCell() {
    return BackgroundConfiguration(Style::ListSidebarCell).updated({});
}

BackgroundConfiguration BackgroundConfiguration::listAccompaniedSidebarCell() {
    return BackgroundConfiguration(Style::ListAccompaniedSidebarCell).updated({});
}

BackgroundConfiguration BackgroundConfiguration::updated(const CellConfigurationState &state) const {
    // TableCell{Plain,Grouped}BackgroundColor, which are systemBackground and
    // secondarySystemGroupedBackground, and systemGray4 while highlighted or selected.
    auto result = *this;
    const bool emphasized =
        state.isHighlighted || state.isSelected || state.cellDropState == CellDropState::Targeted;
    switch (style_) {
        case Style::Custom:
            break;
        case Style::ListPlainCell:
            result.backgroundColor = state.isSwiped
                                         ? Color::systemGray5()
                                         : (emphasized ? Color::systemGray4() : Color::systemBackground());
            break;
        case Style::ListGroupedCell:
            result.backgroundColor =
                state.isSwiped
                    ? Color::systemGray5()
                    : (emphasized ? Color::systemGray4() : Color::secondarySystemGroupedBackground());
            break;
        case Style::ListPlainHeaderFooter:
            result.backgroundColor = Color::systemBackground();
            break;
        case Style::ListGroupedHeaderFooter:
        case Style::ListSidebarHeader:
            result.backgroundColor = Color::clear();
            break;
        case Style::ListSidebarCell:
        case Style::ListAccompaniedSidebarCell:
            // A selected sidebar row fills with quaternarySystemFill in a 26-point rounded shape,
            // capped at half the row's height.
            result.backgroundColor = emphasized ? Color::quaternarySystemFill() : Color::clear();
            result.cornerRadius = 26;
            break;
    }
    return result;
}

Color BackgroundConfiguration::resolvedBackgroundColor(const Color &tintColor) const {
    const auto color = backgroundColor.value_or(tintColor);
    return backgroundColorTransformer ? backgroundColorTransformer(color) : color;
}
} // namespace uiui
