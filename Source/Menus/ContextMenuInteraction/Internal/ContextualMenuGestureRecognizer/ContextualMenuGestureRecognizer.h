//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"

namespace uiui::detail::contextMenu {

// Recognizes a contextual click, a pointer press with the secondary button or with Control held. It begins
// when the press begins, changes while it moves and ends when it lifts; any other press fails it.
class ContextualMenuGestureRecognizer : public GestureRecognizer {
    public:
    // The primary and secondary buttons (3).
    EventButtonMask defaultAllowedMouseButtons() const override {
        return EventButtonMask::Primary | EventButtonMask::Secondary;
    }

    protected:
    // While Possible, the recognizer begins when the event holds Control or the secondary mouse button
    // and fails otherwise.
    void touchesBegan(const Touches &touches, const Event &event) override;

    // Began or Changed becomes Changed.
    void touchesMoved(const Touches &touches, const Event &event) override;

    void touchesEnded(const Touches &touches, const Event &event) override;

    // Cancelled once it has begun, failed otherwise.
    void touchesCancelled(const Touches &touches, const Event &event) override;
};

} // namespace uiui::detail::contextMenu
