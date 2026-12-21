//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewList/Internal/SwipeDismissalGestureRecognizer/SwipeDismissalGestureRecognizer.h"
#include <cmath>

namespace uiui::detail::list {
SwipeDismissalGestureRecognizer::SwipeDismissalGestureRecognizer(ShouldDismiss shouldDismiss)
    : shouldDismiss_(std::move(shouldDismiss)) {
    setDelaysTouchesBegan(true);
    setDelaysTouchesEnded(true);
}

void SwipeDismissalGestureRecognizer::pointerEvent(const PointerEvent &event) {
    switch (event.phase) {
        case PointerPhase::Began:
            origin_ = event.location;
            if (shouldDismiss_(event.location, false)) {
                setState(GestureState::Ended);
            }
            break;
        case PointerPhase::Moved:
            if (std::abs(event.location.x - origin_.x) > 10 || std::abs(event.location.y - origin_.y) > 10) {
                setState(GestureState::Failed);
            }
            break;
        case PointerPhase::Ended:
            setState(shouldDismiss_(event.location, true) ? GestureState::Ended : GestureState::Failed);
            break;
        case PointerPhase::Cancelled:
            setState(GestureState::Failed);
            break;
        default:
            break;
    }
}
} // namespace uiui::detail::list
