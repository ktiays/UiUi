//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/Switch/Internal/SwitchMVEGestureTrackingSession.h"
#include "Source/Views/Switch/Internal/SwitchModernVisualElement.h"
#include <cmath>

namespace uiui::detail {

SwitchMVEGestureTrackingSession::SwitchMVEGestureTrackingSession(SwitchModernVisualElement &visualElement)
    : visualElement_(visualElement),
      naturalLayoutDirection_(visualElement.shouldReverseLayoutDirection() ? -1 : 1) {
    reset();
}

void SwitchMVEGestureTrackingSession::reset() {
    pendingDisplayedOnValueInitiatingGesture_ = nullptr;
    lastCommittedOnValue_ = visualElement_.displayedOn();
    displayedOnValue_ = visualElement_.displayedOn();
    updateMovementVectorForPanInitiatedChanges();
}

void SwitchMVEGestureTrackingSession::setDisplayedOnValue(bool on) {
    displayedOnValue_ = on;
    updateMovementVectorForPanInitiatedChanges();
}

void SwitchMVEGestureTrackingSession::setPendingDisplayedOnValue(bool on, const GestureRecognizer *gesture) {
    pendingDisplayedOnValue_ = on;
    pendingDisplayedOnValueInitiatingGesture_ = gesture;
    updateMovementVectorForPanInitiatedChanges();
}

void SwitchMVEGestureTrackingSession::invalidatePendingOnValue() {
    setPendingDisplayedOnValue(displayedOnValue_, nullptr);
}

bool SwitchMVEGestureTrackingSession::pendingDisplayedOnValueIsValid() const {
    return pendingDisplayedOnValueInitiatingGesture_ != nullptr;
}

bool SwitchMVEGestureTrackingSession::updatePendingDisplayedOnValueIfMovementIsEnoughToInitiateChange(
    double movement, const GestureRecognizer *gesture
) {
    const bool enough = isMovementDirectionAndMagnitudeEnoughToPerformOnOffChange(movement);
    if (enough) {
        setPendingDisplayedOnValue(movementVectorForPanInitiatedChangeTargetOnValue_, gesture);
    }
    return enough;
}

bool SwitchMVEGestureTrackingSession::canApplyPendingOnValueForGesture(
    const GestureRecognizer *gesture
) const {
    return pendingDisplayedOnValueInitiatingGesture_ == gesture;
}

void SwitchMVEGestureTrackingSession::applyPendingDisplayedOnValueAndSendActions() {
    applyPendingChangesIfNecessary();
    sendStateChangeActionsIfNecessary();
}

void SwitchMVEGestureTrackingSession::applyPendingDisplayedOnValueWithoutSendingActions() {
    applyPendingChangesIfNecessary();
}

bool SwitchMVEGestureTrackingSession::gestureIsInEndState(GestureState state) {
    return state == GestureState::Ended || state == GestureState::Cancelled || state == GestureState::Failed;
}

void SwitchMVEGestureTrackingSession::applyPendingChangesIfNecessary() {
    if (!pendingDisplayedOnValueIsValid()) {
        return;
    }
    if (pendingDisplayedOnValue_ != visualElement_.displayedOn()) {
        visualElement_.interactiveChangeToDisplayedOn(pendingDisplayedOnValue_);
    }
    pendingDisplayedOnValueInitiatingGesture_ = nullptr;
}

void SwitchMVEGestureTrackingSession::sendStateChangeActionsIfNecessary() {
    if (displayedOnValue_ != lastCommittedOnValue_) {
        lastCommittedOnValue_ = displayedOnValue_;
        visualElement_.sendStateChangeActions();
    }
}

bool SwitchMVEGestureTrackingSession::isMovementDirectionTrackableForPossibleOnOffChange(
    double movement
) const {
    return (movement > 0) != (movementVectorForPanInitiatedChangeX_ <= 0);
}

bool SwitchMVEGestureTrackingSession::isMovementDirectionAndMagnitudeEnoughToPerformOnOffChange(
    double movement
) const {
    return isMovementDirectionTrackableForPossibleOnOffChange(movement) &&
           std::abs(movement) > std::abs(movementVectorForPanInitiatedChangeX_);
}

void SwitchMVEGestureTrackingSession::updateMovementVectorForPanInitiatedChanges() {
    movementVectorForPanInitiatedChangeX_ =
        (displayedOnValue_ ? -naturalLayoutDirection_ : naturalLayoutDirection_) * 25;
    movementVectorForPanInitiatedChangeTargetOnValue_ = !displayedOnValue_;
}

} // namespace uiui::detail
