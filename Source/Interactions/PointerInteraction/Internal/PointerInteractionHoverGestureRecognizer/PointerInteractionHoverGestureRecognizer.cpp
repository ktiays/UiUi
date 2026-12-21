//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PointerInteraction/Internal/PointerInteractionHoverGestureRecognizer/PointerInteractionHoverGestureRecognizer.h"

namespace uiui::detail::pointerInteraction {

bool PointerInteractionHoverGestureRecognizer::canPrevent(
    const std::shared_ptr<GestureRecognizer> &other
) const {
    const auto current = state();
    return std::dynamic_pointer_cast<PointerInteractionHoverGestureRecognizer>(other) != nullptr &&
           current != GestureState::Ended && current != GestureState::Cancelled &&
           current != GestureState::Failed;
}

bool PointerInteractionHoverGestureRecognizer::canBePreventedBy(
    const std::shared_ptr<GestureRecognizer> &other
) const {
    return std::dynamic_pointer_cast<PointerInteractionHoverGestureRecognizer>(other) != nullptr;
}

std::optional<ipr::Point>
PointerInteractionHoverGestureRecognizer::locationInView(const std::shared_ptr<View> &view) const {
    const auto current = state();
    if (!view || (current != GestureState::Began && current != GestureState::Changed)) {
        return std::nullopt;
    }
    return HoverGestureRecognizer::locationInView(view);
}

} // namespace uiui::detail::pointerInteraction
