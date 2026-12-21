//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"
#include <optional>

namespace uiui::detail::contextMenu {
// The menu container adds it when the menu presents. It receives the touch that presented the menu by
// touch continuation, records where the finger was, and begins once the finger has moved its hysteresis
// from there; its action then transfers the touch to the menu's selection recognizer. It fails or cancels
// when a second touch joins the event.
class ActionScrubbingHandoffGestureRecognizer final : public GestureRecognizer {
    public:
    // Named com.apple.UIKit.ContextMenuActionPanHandoff, cancelsTouchesInView NO, hysteresis 10.
    ActionScrubbingHandoffGestureRecognizer();

    // -hysteresis: the distance in points the finger must move from its location when the recognizer
    // received it.
    double hysteresis() const {
        return hysteresis_;
    }

    // -setHysteresis:. The container sets 0 for a menu style that allows immediate selection.
    void setHysteresis(double hysteresis);

    bool hasActiveEvents() const {
        return hasActiveTouchesEvent();
    }

    // +_supportsTouchContinuation: YES, the default.

    // -canPreventGestureRecognizer:: NO.
    bool canPrevent(const std::shared_ptr<GestureRecognizer> &) const override {
        return false;
    }

    // -canBePreventedByGestureRecognizer:: NO.
    bool canBePreventedBy(const std::shared_ptr<GestureRecognizer> &) const override {
        return false;
    }

    // -_acceptsBeingFailureRequirementForGestureRecognizer: and
    // -_acceptsBeingFailureDependentOnGestureRecognizer: answer NO; UiUi has no such checks, and no UiUi
    // recognizer forms a failure relation with this one.

    protected:
    // -touchesBegan:withEvent:: the initial location is -locationInView:nil (whole points), then
    // _beginGestureIfPossible.
    void touchesBegan(const Touches &touches, const Event &event) override;

    // -touchesMoved:withEvent:: Possible → _beginGestureIfPossible; Began or Changed → Changed while the
    // gesture is still valid, Cancelled otherwise.
    void touchesMoved(const Touches &touches, const Event &event) override;

    // -touchesEnded:withEvent:: Ended.
    void touchesEnded(const Touches &touches, const Event &event) override;

    // -touchesCancelled:withEvent:: Cancelled.
    void touchesCancelled(const Touches &touches, const Event &event) override;

    private:
    // -_beginGestureIfPossible: while Possible, Failed when the gesture is no longer valid, Began once the
    // hysteresis is satisfied.
    void beginGestureIfPossible();

    // -_gestureIsStillValid: the active touches event has fewer than two touches.
    bool gestureIsStillValid() const;

    // -_satisfiedHysteresis: the distance from the initial location to -locationInView:nil is at least the
    // hysteresis.
    bool satisfiedHysteresis() const;

    double hysteresis_ = 10;
    // _initialLocation, in root coordinates. UIKit leaves it at its last value between touches.
    ipr::Point initialLocation_;
};
} // namespace uiui::detail::contextMenu
