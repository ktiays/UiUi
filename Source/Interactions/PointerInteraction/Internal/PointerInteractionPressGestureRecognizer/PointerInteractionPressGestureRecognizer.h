//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"

namespace uiui::detail::pointerInteraction {

class PointerInteractionPressGestureRecognizer final : public LongPressGestureRecognizer {
    public:
    PointerInteractionPressGestureRecognizer();

    // Another pointer interaction press recognizer, while this one has not ended.
    bool canPrevent(const std::shared_ptr<GestureRecognizer> &other) const override;

    bool canBePreventedBy(const std::shared_ptr<GestureRecognizer> &other) const override;

    bool canCancel(const std::shared_ptr<GestureRecognizer> &other) const override {
        return false;
    }

    bool shouldReceiveTouch(const Touch &touch, const Event &event) const override {
        return touch.isPointerTouch();
    }
};

} // namespace uiui::detail::pointerInteraction
