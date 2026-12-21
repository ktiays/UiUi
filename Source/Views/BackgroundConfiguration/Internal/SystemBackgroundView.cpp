//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/BackgroundConfiguration/Internal/SystemBackgroundView.h"
#include <algorithm>

namespace uiui::detail {
void SystemBackgroundView::setConfiguration(BackgroundConfiguration configuration) {
    configuration_ = std::move(configuration);
    setUserInteractionEnabled(false);
    if (customView_ != configuration_.customView) {
        if (customView_) {
            customView_->removeFromSuperview();
        }
        customView_ = configuration_.customView;
        if (customView_) {
            insertSubview(customView_, 0);
        }
    }
    updateFill();
    setNeedsLayout();
}

void SystemBackgroundView::setMaskedCorners(CornerMask corners, std::optional<double> cornerRadius) {
    if (corners == maskedCorners_ && cornerRadius == listCornerRadius_) {
        return;
    }
    maskedCorners_ = corners;
    listCornerRadius_ = cornerRadius;
    setNeedsLayout();
}

void SystemBackgroundView::setOwnerLayoutMargins(EdgeInsets margins) {
    if (margins == ownerMargins_) {
        return;
    }
    ownerMargins_ = margins;
    setNeedsLayout();
}

void SystemBackgroundView::updateFill() {
    if (!fill_) {
        fill_ = std::make_shared<View>();
        fill_->setUserInteractionEnabled(false);
        addSubview(fill_);
    }
    fill_->setBackgroundColor(configuration_.resolvedBackgroundColor(Color::tintColor()));
}

void SystemBackgroundView::layoutSubviews() {
    if (!fill_) {
        updateFill();
    }
    const auto size = bounds().size;
    auto insets = configuration_.backgroundInsets;
    const auto edges = static_cast<unsigned>(configuration_.edgesAddingLayoutMarginsToBackgroundInsets);
    insets.top += edges & static_cast<unsigned>(ScreenEdge::Top) ? ownerMargins_.top : 0;
    insets.leading += edges & static_cast<unsigned>(ScreenEdge::Left) ? ownerMargins_.left : 0;
    insets.bottom += edges & static_cast<unsigned>(ScreenEdge::Bottom) ? ownerMargins_.bottom : 0;
    insets.trailing += edges & static_cast<unsigned>(ScreenEdge::Right) ? ownerMargins_.right : 0;
    const ipr::Rect frame{
        insets.leading,
        insets.top,
        std::max(0.0, size.width - insets.leading - insets.trailing),
        std::max(0.0, size.height - insets.top - insets.bottom)
    };
    // The list's radius applies to its masked corners; the configuration's radius to the others.
    const double list = listCornerRadius_.value_or(configuration_.cornerRadius);
    // A radius never exceeds half the shorter side.
    const double cap = std::min(frame.size.width, frame.size.height) / 2;
    const auto radius = [&](CornerMask corner) {
        const double value = contains(maskedCorners_, corner) ? std::max(list, configuration_.cornerRadius)
                                                              : configuration_.cornerRadius;
        return std::min(cap, value);
    };
    const ipr::CornerRadii radii{
        radius(CornerMask::MinXMinY),
        radius(CornerMask::MinXMaxY),
        radius(CornerMask::MaxXMaxY),
        radius(CornerMask::MaxXMinY)
    };
    for (const auto &view : {fill_, customView_}) {
        if (view) {
            view->setFrame(frame);
            view->layer()->setCornerRadii(radii);
        }
    }
    if (customView_) {
        customView_->setClipsToBounds(true);
    }
}

void SystemBackgroundView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    updateFill();
}
} // namespace uiui::detail
