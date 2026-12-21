//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/ScrollView/Internal/ScrollIndicatorView.h"

namespace uiui::detail {

ScrollIndicatorView::ScrollIndicatorView(bool vertical) : vertical_(vertical) {
    layer()->setName(vertical ? "VerticalScrollIndicator" : "HorizontalScrollIndicator");
    setUserInteractionEnabled(false);
}

void ScrollIndicatorView::ensureFill() {
    if (fill_) {
        return;
    }
    fill_ = std::make_shared<View>();
    fill_->setUserInteractionEnabled(false);
    fill_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    addSubview(fill_);
    View::performWithoutAnimation([&] {
        fill_->setBackgroundColor(color_);
        fill_->setFrame(fillFrame());
        fill_->layer()->setCornerRadius(Thickness * 0.5);
    });
}

void ScrollIndicatorView::setFillColor(Color color) {
    color_ = std::move(color);
    if (fill_) {
        View::performWithoutAnimation([&] { fill_->setBackgroundColor(color_); });
    }
}

ipr::Rect ScrollIndicatorView::fillFrame() const {
    const auto size = bounds().size;
    if (!expanded_) {
        return {0, 0, size.width, size.height};
    }
    const double growth = ExpandedThickness - Thickness;
    // The fill grows away from the edge the indicator sits against.
    return vertical_ ? ipr::Rect{-growth, 0, ExpandedThickness, size.height}
                     : ipr::Rect{0, -growth, size.width, ExpandedThickness};
}

void ScrollIndicatorView::setExpanded(bool expanded, bool animated) {
    ensureFill();
    if (expanded_ == expanded) {
        return;
    }
    expanded_ = expanded;
    const auto apply = [this] { fill_->setFrame(fillFrame()); };
    fill_->layer()->setCornerRadius(expanded ? ExpandedThickness * 0.5 : Thickness * 0.5);
    if (animated) {
        View::animateSpring(expanded ? 0.2 : 0.3, 0, 0, 0, AnimationOptions(), apply);
    } else {
        View::performWithoutAnimation(apply);
    }
}

void ScrollIndicatorView::layoutSubviews() {
    ensureFill();
    const auto frame = fillFrame();
    const auto current = fill_->bounds().size;
    // Only the length follows the indicator; the thickness belongs to the expansion animation.
    if ((vertical_ && current.height != frame.size.height) ||
        (!vertical_ && current.width != frame.size.width)) {
        View::performWithoutAnimation([&] { fill_->setFrame(frame); });
    }
}

} // namespace uiui::detail
