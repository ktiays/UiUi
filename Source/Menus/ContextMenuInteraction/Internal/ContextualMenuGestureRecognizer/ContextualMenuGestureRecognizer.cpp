//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenuInteraction/Internal/ContextualMenuGestureRecognizer/ContextualMenuGestureRecognizer.h"

namespace uiui::detail::contextMenu {

void ContextualMenuGestureRecognizer::touchesBegan(const Touches &, const Event &event) {
    if (state() != GestureState::Possible) {
        return;
    }
    const bool contextualClick =
        (event.modifierFlags() & KeyModifierFlags::Control) != KeyModifierFlags::None ||
        (event.buttonMask() & EventButtonMask::Secondary) != EventButtonMask::None;
    setState(contextualClick ? GestureState::Began : GestureState::Failed);
}

void ContextualMenuGestureRecognizer::touchesMoved(const Touches &, const Event &) {
    if (state() == GestureState::Began || state() == GestureState::Changed) {
        setState(GestureState::Changed);
    }
}

void ContextualMenuGestureRecognizer::touchesEnded(const Touches &, const Event &) {
    if (state() == GestureState::Began || state() == GestureState::Changed) {
        setState(GestureState::Ended);
    }
}

void ContextualMenuGestureRecognizer::touchesCancelled(const Touches &, const Event &) {
    const auto current = state();
    setState(current != GestureState::Possible ? GestureState::Cancelled : GestureState::Failed);
}

} // namespace uiui::detail::contextMenu
