//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenuInteraction/Internal/VariableGestureContextMenuInteraction/VariableGestureContextMenuInteraction.h"

namespace uiui::detail::contextMenu {

VariableGestureContextMenuInteraction::VariableGestureContextMenuInteraction(
    const std::shared_ptr<ContextMenuInteractionDelegate> &delegate, Presenter presenter
)
    : ContextMenuInteraction(delegate), presenter_(std::move(presenter)) {}

void VariableGestureContextMenuInteraction::setPresentOnTouchDown(bool presentOnTouchDown) {
    if (presentOnTouchDown == presentOnTouchDown_) {
        return;
    }
    presentOnTouchDown_ = presentOnTouchDown;
    setDrivers(interactionDrivers());
}

std::vector<ClickInteractionDriverKind> VariableGestureContextMenuInteraction::interactionDrivers() const {
    if (presentOnTouchDown_) {
        return {ClickInteractionDriverKind::TouchDown, ClickInteractionDriverKind::Press};
    }
    return {ClickInteractionDriverKind::ControlLongPress, ClickInteractionDriverKind::SecondaryClick};
}

ContextMenuInteractionAppearance VariableGestureContextMenuInteraction::menuAppearance() const {
    const auto appearance = ContextMenuInteraction::menuAppearance();
    if (prefersCompactAppearance_ && appearance != ContextMenuInteractionAppearance::Unknown) {
        return ContextMenuInteractionAppearance::Compact;
    }
    return appearance;
}

void VariableGestureContextMenuInteraction::didMoveToView(const std::shared_ptr<View> &view) {
    setDrivers(interactionDrivers());
    ContextMenuInteraction::didMoveToView(view);
}

bool VariableGestureContextMenuInteraction::presentMenuForConfiguration(
    const std::shared_ptr<ContextMenuConfiguration> &
) {
    return presenter_ && presenter_();
}

} // namespace uiui::detail::contextMenu
