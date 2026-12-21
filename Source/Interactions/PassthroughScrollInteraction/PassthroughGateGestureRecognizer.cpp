//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PassthroughScrollInteraction/PassthroughGateGestureRecognizer.h"

namespace uiui::detail {
PassthroughGateGestureRecognizer::PassthroughGateGestureRecognizer() {
    setCancelsTouchesInView(true);
    setEatsTouches(true);
}

void PassthroughGateGestureRecognizer::setEatsTouches(bool eats) {
    setDelaysTouchesBegan(eats);
    setDelaysTouchesEnded(eats);
}

void PassthroughGateGestureRecognizer::open() {
    if (state() == GestureState::Possible) {
        setState(GestureState::Failed);
    }
}

void PassthroughGateGestureRecognizer::endClosed() {
    if (state() == GestureState::Possible) {
        setState(GestureState::Ended);
    }
}

void PassthroughGateGestureRecognizer::touchesCancelled(const Touches &, const Event &) {
    open();
}
} // namespace uiui::detail
