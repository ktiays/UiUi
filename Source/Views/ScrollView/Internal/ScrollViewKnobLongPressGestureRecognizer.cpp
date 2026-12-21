//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/ScrollView/Internal/ScrollViewKnobLongPressGestureRecognizer.h"
#include "UiUi/Views/ScrollView/ScrollView.h"

namespace uiui::detail {

ScrollViewKnobLongPressGestureRecognizer::ScrollViewKnobLongPressGestureRecognizer()
    : LongPressGestureRecognizer(0.1) {
    // The scroll view's own pan tracks the finger while scrubbing; the press only starts it.
    setCancelsTouchesInView(true);
    setDelaysTouchesEnded(false);
}

bool ScrollViewKnobLongPressGestureRecognizer::acceptsPointer(const PointerEvent &event) const {
    if (event.kind == PointerKind::Mouse || !LongPressGestureRecognizer::acceptsPointer(event)) {
        return false;
    }
    const auto owner = std::dynamic_pointer_cast<ScrollView>(view());
    if (!owner) {
        return false;
    }
    std::shared_ptr<View> root = owner;
    while (root->superview()) {
        root = root->superview();
    }
    const auto location = root->convertPointToView(event.location, owner);
    axis_ = location ? owner->scrubbingAxisForPoint(*location) : Axis::Neither;
    if (axis_ == Axis::Neither) {
        return false;
    }
    owner->knobPressWillReceiveContact(*location);
    return true;
}

} // namespace uiui::detail
