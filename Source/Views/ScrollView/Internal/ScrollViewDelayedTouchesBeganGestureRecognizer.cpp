//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/ScrollView/Internal/ScrollViewDelayedTouchesBeganGestureRecognizer.h"

namespace uiui::detail {

ScrollViewDelayedTouchesBeganGestureRecognizer::ScrollViewDelayedTouchesBeganGestureRecognizer() {
    setDelaysTouchesBegan(true);
    setDelaysTouchesEnded(false);
    setCancelsTouchesInView(false);
}

bool ScrollViewDelayedTouchesBeganGestureRecognizer::acceptsPointer(const PointerEvent &event) const {
    return event.kind != PointerKind::Mouse && GestureRecognizer::acceptsPointer(event);
}

void ScrollViewDelayedTouchesBeganGestureRecognizer::pointerEvent(const PointerEvent &event) {
    switch (event.phase) {
        case PointerPhase::Began:
            if (deadline_ == 0) {
                deadline_ = event.timestamp + TouchDelay;
            }
            break;
        case PointerPhase::Ended:
        case PointerPhase::Cancelled:
            // The withheld began phase is delivered before the end.
            setState(GestureState::Failed);
            break;
        case PointerPhase::Moved:
            break;
    }
}

void ScrollViewDelayedTouchesBeganGestureRecognizer::advanceTime(double timestamp) {
    if (deadline_ > 0 && timestamp >= deadline_) {
        setState(GestureState::Failed);
    }
}

void ScrollViewDelayedTouchesBeganGestureRecognizer::reset() {
    deadline_ = 0;
}

} // namespace uiui::detail
