//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/GestureRecognizer.h"

namespace uiui::detail {

class SwitchModernVisualElement;

// UISwitchMVEGestureTrackingSession: the on value a switch gesture has asked for, which gesture asked for
// it, and the last value the switch reported to its control. A gesture sets a pending value; the long
// press applies it; actions are sent only when the displayed value differs from the last committed one.
class SwitchMVEGestureTrackingSession {
    public:
    // The natural layout direction is -1 when the element reverses its layout direction at this moment,
    // else 1, and stays so.
    explicit SwitchMVEGestureTrackingSession(SwitchModernVisualElement &visualElement);

    void reset();

    bool displayedOnValue() const {
        return displayedOnValue_;
    }

    double naturalLayoutDirection() const {
        return naturalLayoutDirection_;
    }

    double movementVectorForPanInitiatedChange() const {
        return movementVectorForPanInitiatedChangeX_;
    }

    void setDisplayedOnValue(bool on);

    void setPendingDisplayedOnValue(bool on, const GestureRecognizer *gesture);

    void invalidatePendingOnValue();

    bool pendingDisplayedOnValueIsValid() const;

    bool updatePendingDisplayedOnValueIfMovementIsEnoughToInitiateChange(
        double movement, const GestureRecognizer *gesture
    );

    bool canApplyPendingOnValueForGesture(const GestureRecognizer *gesture) const;

    void applyPendingDisplayedOnValueAndSendActions();

    void applyPendingDisplayedOnValueWithoutSendingActions();

    // Ended, cancelled or failed.
    static bool gestureIsInEndState(GestureState state);

    private:
    void applyPendingChangesIfNecessary();

    void sendStateChangeActionsIfNecessary();

    bool isMovementDirectionTrackableForPossibleOnOffChange(double movement) const;

    bool isMovementDirectionAndMagnitudeEnoughToPerformOnOffChange(double movement) const;

    void updateMovementVectorForPanInitiatedChanges();

    SwitchModernVisualElement &visualElement_;
    const GestureRecognizer *pendingDisplayedOnValueInitiatingGesture_ = nullptr;
    double naturalLayoutDirection_ = 1;
    // The signed horizontal movement that changes the displayed value: 25 points toward the side the
    // knob does not rest on, in the natural layout direction (UIKit's
    // _movementVectorForPanInitiatedChangeY).
    double movementVectorForPanInitiatedChangeX_ = 0;
    bool movementVectorForPanInitiatedChangeTargetOnValue_ = false;
    bool displayedOnValue_ = false;
    bool pendingDisplayedOnValue_ = false;
    bool lastCommittedOnValue_ = false;
};

} // namespace uiui::detail
