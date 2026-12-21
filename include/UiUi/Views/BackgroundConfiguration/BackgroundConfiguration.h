//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Colors/Color.h"
#include "UiUi/Events/PointerEvent.h"
#include "UiUi/Views/CollectionView/CellConfigurationState.h"
#include "UiUi/Views/View/EdgeInsets.h"
#include <functional>
#include <memory>
#include <optional>

namespace uiui {
class View;

// The background of a cell or header described as a value, as UIBackgroundConfiguration. The system
// configurations update their colors for the cell's state; a custom configuration stays as set.
// Strokes and visual effects are not provided.
class BackgroundConfiguration {
    public:
    using ColorTransformer = std::function<Color(const Color &)>;

    // No fill.
    static BackgroundConfiguration clear();

    static BackgroundConfiguration listPlainCell();

    static BackgroundConfiguration listPlainHeaderFooter();

    static BackgroundConfiguration listGroupedCell();

    static BackgroundConfiguration listGroupedHeaderFooter();

    static BackgroundConfiguration listSidebarHeader();

    static BackgroundConfiguration listSidebarCell();

    static BackgroundConfiguration listAccompaniedSidebarCell();

    // A copy for the state: the system configurations take their highlighted and selected colors.
    BackgroundConfiguration updated(const CellConfigurationState &state) const;

    // A view drawn below the fill.
    std::shared_ptr<View> customView;

    double cornerRadius = 0;

    DirectionalEdgeInsets backgroundInsets;

    // Edges whose inset also includes the layout margins of the view the background belongs to.
    ScreenEdge edgesAddingLayoutMarginsToBackgroundInsets = ScreenEdge::None;

    // The fill; unset uses the tint color.
    std::optional<Color> backgroundColor;

    ColorTransformer backgroundColorTransformer;

    // The fill after the transformer, as resolvedBackgroundColorForTintColor:.
    Color resolvedBackgroundColor(const Color &tintColor) const;

    private:
    enum class Style {
        Custom,
        ListPlainCell,
        ListPlainHeaderFooter,
        ListGroupedCell,
        ListGroupedHeaderFooter,
        ListSidebarHeader,
        ListSidebarCell,
        ListAccompaniedSidebarCell
    };

    explicit BackgroundConfiguration(Style style) : style_(style) {}

    Style style_ = Style::Custom;
};
} // namespace uiui
