//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Controllers/NavigationController/Internal/NavigationPopGestureRecognizer.h"
#include "Source/Interactions/PassthroughScrollInteraction/PassthroughScrollGestureRecognizer.h"

namespace uiui {
void NavigationPopGestureRecognizer::pointerEvent(const PointerEvent &event) {
    timestamp_ = event.timestamp;
    ScreenEdgePanGestureRecognizer::pointerEvent(event);
}

bool NavigationPopGestureRecognizer::shouldTryToBegin(ipr::Point movement) {
    setHysteresis(15);
    return ScreenEdgePanGestureRecognizer::shouldTryToBegin(movement);
}

void NavigationPopGestureRecognizer::reset() {
    setHysteresis(15);
    ScreenEdgePanGestureRecognizer::reset();
}

bool NavigationPopGestureRecognizer::shouldRequireFailureOf(
    const GestureRecognizer &, const GestureRecognizer &other
) {
    return dynamic_cast<const detail::PassthroughScrollGestureRecognizer *>(&other) != nullptr;
}
} // namespace uiui
