//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutSection.h"

namespace uiui::detail::list {
// The element kind of a list section's background color decoration.
inline const std::string backgroundElementKind = "CollectionViewListLayoutSectionBackgroundColorElementKind";

// One full-width row per item with an estimated height, the appearance's insets, headers and footers, and,
// on each element's attributes, the list's corners, margins and separators.
class ListLayoutSection final : public CollectionLayoutSection {
    public:
    static std::shared_ptr<ListLayoutSection> make(
        const CollectionLayoutListConfiguration &configuration, const CollectionLayoutEnvironment &environment
    );

    const CollectionLayoutListConfiguration &configuration() const {
        return configuration_;
    }

    void enrichLayoutAttributes(
        CollectionViewLayoutAttributes &attributes,
        size_t itemCount,
        const CollectionLayoutInteractionState &state
    ) const override;

    // The first section's top spacing depends on the collapse request.
    bool shouldInvalidateForScrollViewLayoutAdjustmentsChange() const override {
        return true;
    }

    private:
    void configureSeparator(
        CollectionViewLayoutAttributes &attributes,
        bool bottom,
        size_t itemCount,
        const CollectionLayoutInteractionState &state
    ) const;

    // Whether the item at the index path is the first-item header of the section.
    bool isHeaderItem(size_t item) const;

    ListLayoutSection(
        std::shared_ptr<CollectionLayoutGroup> group, const CollectionLayoutListConfiguration &configuration
    )
        : CollectionLayoutSection(std::move(group)), configuration_(configuration) {}

    CollectionLayoutListConfiguration configuration_;
    Color backgroundColor_;
    DirectionalEdgeInsets cellMargins_;
    double cornerRadius_ = 0;
};

// The background of a list of the appearance: systemBackground for plain lists,
// systemGroupedBackground for grouped ones and secondarySystemBackground for sidebars.
Color defaultBackgroundColor(CollectionLayoutListAppearance appearance);

// The estimated row height of an appearance: the body font's line spacing, capped at the XXXL category,
// plus 30 on iOS 26 and later, or twice it in sidebars.
double defaultRowHeight(CollectionLayoutListAppearance appearance, const TraitCollection &traits);
} // namespace uiui::detail::list
