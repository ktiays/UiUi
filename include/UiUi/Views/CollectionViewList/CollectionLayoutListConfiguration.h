//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionViewList/ListLayoutAttributes.h"
#include "UiUi/Menus/SwipeActionsConfiguration/SwipeActionsConfiguration.h"
#include "UiUi/Views/CollectionView/IndexPath.h"
#include <optional>

namespace uiui {
// Whether a separator shows, as UIListSeparatorConfiguration.Visibility.
enum class ListSeparatorVisibility { Automatic, Visible, Hidden };

// The separators of a list section, as UIListSeparatorConfiguration. Automatic visibility and
// unset insets follow the list's appearance and each cell's text.
struct ListSeparatorConfiguration {
    ListSeparatorVisibility topSeparatorVisibility = ListSeparatorVisibility::Automatic;
    ListSeparatorVisibility bottomSeparatorVisibility = ListSeparatorVisibility::Automatic;
    std::optional<DirectionalEdgeInsets> topSeparatorInsets;
    std::optional<DirectionalEdgeInsets> bottomSeparatorInsets;
    Color color = Color::separator();
};

// Where a list section's header comes from, as UICollectionLayoutListConfiguration.HeaderMode.
enum class CollectionLayoutListHeaderMode { None, Supplementary, FirstItemInSection };

enum class CollectionLayoutListFooterMode { None, Supplementary };

// The configuration of list sections, as UICollectionLayoutListConfiguration. Content hugging and the item
// separator handler are not provided.
struct CollectionLayoutListConfiguration {
    explicit CollectionLayoutListConfiguration(
        CollectionLayoutListAppearance listAppearance = CollectionLayoutListAppearance::Plain
    );

    using SwipeActionsConfigurationProvider =
        std::function<std::optional<SwipeActionsConfiguration>(const IndexPath &)>;
    SwipeActionsConfigurationProvider leadingSwipeActionsConfigurationProvider;
    SwipeActionsConfigurationProvider trailingSwipeActionsConfigurationProvider;
    CollectionLayoutListAppearance appearance;
    // Sidebars show none by default.
    bool showsSeparators;
    ListSeparatorConfiguration separatorConfiguration;
    // Unset uses the appearance's: systemBackground for plain lists, systemGroupedBackground for
    // grouped ones and secondarySystemBackground for sidebars.
    std::optional<Color> backgroundColor;
    CollectionLayoutListHeaderMode headerMode = CollectionLayoutListHeaderMode::None;
    CollectionLayoutListFooterMode footerMode = CollectionLayoutListFooterMode::None;
    // The space above a supplementary header; unset uses the appearance's.
    std::optional<double> headerTopPadding;
};
} // namespace uiui
