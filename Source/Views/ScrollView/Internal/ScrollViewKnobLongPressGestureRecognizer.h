//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "UiUi/Views/View/Axis.h"

namespace uiui::detail {

// UIScrollViewKnobLongPressGestureRecognizer: a press on or near a visible scroll indicator that starts
// scrubbing. It receives only finger and pencil contacts that land within 20 points of an indicator that
// is visible or faded less than 0.4 seconds ago. The scroll view sets its press duration: 0.1 seconds, or
// 0.25 seconds after a drag.
class ScrollViewKnobLongPressGestureRecognizer final : public LongPressGestureRecognizer {
    public:
    ScrollViewKnobLongPressGestureRecognizer();

    bool acceptsPointer(const PointerEvent &event) const override;

    bool isGestureType(GestureType type) const override {
        return type == GestureType::LongPress || type == GestureType::ScrollViewKnobLongPress;
    }

    // The axis of the indicator the accepted contact landed near.
    Axis axis() const {
        return axis_;
    }

    private:
    mutable Axis axis_ = Axis::Neither;
};

} // namespace uiui::detail
