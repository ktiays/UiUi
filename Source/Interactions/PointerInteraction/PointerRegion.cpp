//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Interactions/PointerInteraction/PointerRegion.h"
#include "UiUi/Views/View/View.h"

namespace uiui {

std::shared_ptr<PointerRegion> PointerRegion::regionWithRect(ipr::Rect rect, std::string identifier) {
    auto region = std::make_shared<PointerRegion>();
    region->rect_ = rect;
    region->identifier_ = std::move(identifier);
    return region;
}

bool PointerRegion::isEqual(const PointerRegion &other) const {
    if (&other == this) {
        return true;
    }
    return identifier_ == other.identifier_ && referenceView_.lock() == other.referenceView_.lock() &&
           rect_ == other.rect_ && generationID_ == other.generationID_ &&
           latchingAxes_ == other.latchingAxes_;
}

std::shared_ptr<PointerRegion> PointerRegion::copy() const {
    return std::make_shared<PointerRegion>(*this);
}

bool pointerRegionsEqual(const std::shared_ptr<PointerRegion> &a, const std::shared_ptr<PointerRegion> &b) {
    if (a == b) {
        return true;
    }
    return a && b && a->isEqual(*b);
}

} // namespace uiui
