//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionViewCell.h"
#include "UiUi/Views/CollectionViewListCell/CellAccessory.h"
#include "UiUi/Views/CollectionViewList/ListLayoutAttributes.h"
#include "UiUi/Views/ListContent/ListContentConfiguration.h"
#include <vector>

namespace uiui {
namespace detail::list {
class AccessoryView;
}

// A cell of a list section, as UICollectionViewListCell: its background and content follow the
// list's appearance, accessories sit beside the content, and the list's separators start at the
// content's text. Headers and footers of a list use it too.
//
// The separators are decoration views of the list section, as in UIKit; the cell reports where they
// start through its preferred layout attributes.
class CollectionViewListCell : public CollectionViewCell {
    public:
    // The content style for the list: a cell, or the header or footer style of its appearance.
    ListContentConfiguration defaultContentConfiguration() const;

    BackgroundConfiguration defaultBackgroundConfiguration() const;

    const std::vector<CellAccessory> &accessories() const {
        return accessories_;
    }

    void setAccessories(std::vector<CellAccessory> accessories);

    size_t indentationLevel() const {
        return indentationLevel_;
    }

    void setIndentationLevel(size_t level);

    double indentationWidth() const {
        return indentationWidth_;
    }

    void setIndentationWidth(double width);

    // separatorLayoutGuide's frame: where the separators run, from the content's text to the
    // trailing margin.
    ipr::Rect separatorLayoutFrame() const;

    ipr::Size sizeThatFits(ipr::Size size) const override;

    std::shared_ptr<CollectionViewLayoutAttributes> preferredLayoutAttributesFittingAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &attributes
    ) override;

    protected:
    void layoutSubviews() override;

    void applyLayoutAttributes(const CollectionViewLayoutAttributes &attributes) override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    // Shows the accessories of the collection view's editing state.
    void updateConfiguration(const CellConfigurationState &state) override;

    std::optional<BackgroundConfiguration> automaticBackgroundConfiguration() const override;

    private:
    struct AccessorySlot {
        std::shared_ptr<detail::list::AccessoryView> view;
        double width = 0;
        bool leading = false;
    };

    void rebuildAccessories();

    // Whether the cell lays out right to left: its effective layout direction.
    bool reversesLayout() const;

    // Sets the layout margins from the list's directional margins.
    void applyListLayoutMargins();

    // The widths the displayed accessories take on each side, with the spacing between them.
    std::pair<double, double> accessoryWidths() const;

    std::vector<CellAccessory> accessories_;
    std::vector<AccessorySlot> slots_;
    std::shared_ptr<const ListLayoutAttributes> list_;
    bool editing_ = false;
    size_t indentationLevel_ = 0;
    double indentationWidth_ = 10;
};
} // namespace uiui
