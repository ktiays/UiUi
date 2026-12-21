//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/HoverGestureRecognizer/HoverGestureRecognizer.h"

namespace uiui::detail::pointerInteraction {

// The hover recognizer a pointer interaction's driver attaches. Unlike UIHoverGestureRecognizer, it
// prevents and is prevented by its own class, so the innermost pointer interaction under the pointer wins.
class PointerInteractionHoverGestureRecognizer final : public HoverGestureRecognizer {
    public:
    // Another pointer interaction hover recognizer, while this one has not ended.
    bool canPrevent(const std::shared_ptr<GestureRecognizer> &other) const override;

    // Another pointer interaction hover recognizer.
    bool canBePreventedBy(const std::shared_ptr<GestureRecognizer> &other) const override;

    // UIHoverGestureRecognizer's location while Began or Changed; otherwise (and for a null view) UIKit
    // answers (DBL_MAX, DBL_MAX), which UiUi reports as no location.
    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view = nullptr) const override;
};

} // namespace uiui::detail::pointerInteraction
