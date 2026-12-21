//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"

namespace uiui::detail {
// Holds a passthrough contact's delivery to the content behind until the passthrough recognizer decides.
// Opening fails the gate, which releases the withheld touches; closing recognizes it, which cancels them.
class PassthroughGateGestureRecognizer final : public GestureRecognizer {
    public:
    PassthroughGateGestureRecognizer();

    // Whether the content's touches wait for the gate (`eatsTouches`).
    void setEatsTouches(bool eats);

    void open();

    void endClosed();

    bool supportsTouchContinuation() const override {
        return false;
    }

    protected:
    void touchesCancelled(const Touches &touches, const Event &event) override;
};
} // namespace uiui::detail
