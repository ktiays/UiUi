//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PointerInteraction/Internal/PointerInteractionPressGestureRecognizer/PointerInteractionPressGestureRecognizer.h"

namespace uiui::detail::pointerInteraction {

PointerInteractionPressGestureRecognizer::PointerInteractionPressGestureRecognizer()
    : LongPressGestureRecognizer(0) {
    setButtonMaskRequired(EventButtonMask::Primary | EventButtonMask::Secondary);
    setCancelsTouchesInView(false);
    setDelaysTouchesEnded(false);
}

bool PointerInteractionPressGestureRecognizer::canPrevent(
    const std::shared_ptr<GestureRecognizer> &other
) const {
    const auto current = state();
    return std::dynamic_pointer_cast<PointerInteractionPressGestureRecognizer>(other) != nullptr &&
           current != GestureState::Ended && current != GestureState::Cancelled &&
           current != GestureState::Failed;
}

bool PointerInteractionPressGestureRecognizer::canBePreventedBy(
    const std::shared_ptr<GestureRecognizer> &other
) const {
    return std::dynamic_pointer_cast<PointerInteractionPressGestureRecognizer>(other) != nullptr;
}

} // namespace uiui::detail::pointerInteraction
