//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionViewListCell/CellAccessory.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "UiUi/Views/Label/Label.h"

namespace uiui::detail::list {
class AccessoryView final : public View {
    public:
    explicit AccessoryView(CellAccessory accessory) : accessory_(std::move(accessory)) {}

    const CellAccessory &accessory() const {
        return accessory_;
    }

    // Builds the content; views cannot add subviews while they are constructed.
    void configure();

    // The slot the accessory is centered in (_layoutWidthForAccessory:withItemWidth:).
    double slotWidth(bool sidebar) const;

    ipr::Size sizeThatFits(ipr::Size size) const override;

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    private:
    // The accessory tap's action.
    void performAction();

    void updateImage();

    CellAccessory accessory_;
    std::shared_ptr<ImageView> image_;
    std::shared_ptr<Label> label_;
};
} // namespace uiui::detail::list
