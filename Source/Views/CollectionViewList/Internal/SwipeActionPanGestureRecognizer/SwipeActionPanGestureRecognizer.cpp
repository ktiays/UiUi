//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewList/Internal/SwipeActionPanGestureRecognizer/SwipeActionPanGestureRecognizer.h"

namespace uiui::detail::list {
SwipeActionPanGestureRecognizer::SwipeActionPanGestureRecognizer() {
    setAllowedPointerKinds({PointerKind::Touch, PointerKind::Pen});
    setMaximumNumberOfTouches(1);
    setAllowedScrollTypesMask(ScrollTypeMask::All);
}

bool SwipeActionPanGestureRecognizer::isGestureType(GestureType type) const {
    return type == GestureType::SwipeActionPan || PanGestureRecognizer::isGestureType(type);
}

bool SwipeActionPanGestureRecognizer::shouldTryToBegin(ipr::Point movement) {
    const auto scroll = activeEventOfType(EventType::Scroll);
    if (scroll && static_cast<const detail::ScrollEvent &>(*scroll).scrollType() == ScrollType::Discrete &&
        velocity().x == 0) {
        return false;
    }
    return PanGestureRecognizer::shouldTryToBegin(movement);
}
} // namespace uiui::detail::list
