//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/TabBar/Internal/ItemView.h"
#include "Source/Views/TabBar/Internal/MaterialUtilities.h"
#include "UiUi/Views/TabBar/TabBar.h"
#include <algorithm>

namespace uiui::detail::tabBar {
ItemView::ItemView(const TabBarItem &item)
    : normalTemplate_(std::make_shared<ipr::Layer>()), selectedTemplate_(std::make_shared<ipr::Layer>()) {
    layer()->setName("TabBarItemView");
    normalTemplate_->setName("TabBarItemNormalTemplate");
    normalTemplate_->setContent(item.content);
    selectedTemplate_->setName("TabBarItemSelectedTemplate");
    selectedTemplate_->setContent(item.selectedContent ? item.selectedContent : item.content);
    stateDidChange();
}

ItemView::~ItemView() {
    normalTemplate_->removeFromSuperlayer();
    selectedTemplate_->removeFromSuperlayer();
}

void ItemView::layoutSubviews() {
    // Templates use content-row coordinates while the control retains its own backing layer.
    auto size = bounds().size;
    if (traitCollection().userInterfaceIdiom == UserInterfaceIdiom::Phone) {
        // TabBarItem supplies a 94 x 54 template. Native buttons change their hit/selection
        // bounds with the item count while retaining the symbol and title dimensions.
        size = {94, 54};
    }
    const auto position = center();
    const ipr::Rect rect{position.x - size.width / 2, position.y - size.height / 2, size.width, size.height};
    setGeometry(normalTemplate_, rect);
    setGeometry(selectedTemplate_, rect);
}

// The template size depends on the idiom (layoutSubviews).
void ItemView::traitCollectionDidChange(const TraitCollection &previous) {
    Control::traitCollectionDidChange(previous);
    if (previous.userInterfaceIdiom != traitCollection().userInterfaceIdiom) {
        setNeedsLayout();
    }
}

void ItemView::stateDidChange() {
    normalTemplate_->setOpacity(isEnabled() ? 1 : 0.35);
    selectedTemplate_->setOpacity(isEnabled() ? 1 : 0.35);
}

void ItemView::setLift(double lift) {
    const double scale = 1 + 0.16 * std::clamp(lift, 0.0, 1.0);
    selectedTemplate_->setTransform(ipr::Transform3D::scale(scale, scale));
}
} // namespace uiui::detail::tabBar
