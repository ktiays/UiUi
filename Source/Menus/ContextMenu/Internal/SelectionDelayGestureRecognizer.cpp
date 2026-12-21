//
//  Created by ktiays on 2026/9/26.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/SelectionDelayGestureRecognizer.h"
#include "UiUi/Events/Touch.h"

namespace uiui::detail::contextMenu {
void SelectionDelayGestureRecognizer::touchesBegan(const Touches &touches, const Event &) {
    if (!deadline_ && !touches.empty()) {
        deadline_ = touches.front()->pointerEvent().timestamp + delay;
    }
}

void SelectionDelayGestureRecognizer::touchesEnded(const Touches &, const Event &) {
    setState(GestureState::Failed);
}

void SelectionDelayGestureRecognizer::touchesCancelled(const Touches &, const Event &) {
    setState(GestureState::Failed);
}

void SelectionDelayGestureRecognizer::advanceTime(double timestamp) {
    if (deadline_ && timestamp >= *deadline_) {
        setState(GestureState::Failed);
    }
}

void SelectionDelayGestureRecognizer::reset() {
    deadline_.reset();
}
} // namespace uiui::detail::contextMenu
