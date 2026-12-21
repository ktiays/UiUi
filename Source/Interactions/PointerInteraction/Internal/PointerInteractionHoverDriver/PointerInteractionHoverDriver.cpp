//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Interactions/PointerInteraction/Internal/PointerInteractionHoverDriver/PointerInteractionHoverDriver.h"
#include "UiUi/Interactions/PointerInteraction/PointerInteraction.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerArbiter/PointerArbiter.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerInteractionHoverGestureRecognizer/PointerInteractionHoverGestureRecognizer.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerInteractionPressGestureRecognizer/PointerInteractionPressGestureRecognizer.h"
#include "UiUi/Views/View/View.h"
#include <stdexcept>

namespace uiui::detail::pointerInteraction {

HoverDriver::HoverDriver(PointerInteraction &sink) : sink_(&sink) {}

HoverDriver::~HoverDriver() = default;

std::optional<ipr::Point> HoverDriver::locationInView(const std::shared_ptr<View> &view) const {
    return hoverGestureRecognizer_ ? hoverGestureRecognizer_->locationInView(view) : std::nullopt;
}

bool HoverDriver::isActive() const {
    if (!hoverGestureRecognizer_) {
        return false;
    }
    const auto state = hoverGestureRecognizer_->state();
    return state == GestureState::Began || state == GestureState::Changed;
}

void HoverDriver::invalidate() {
    invalid_ = true;
}

void HoverDriver::performPendingInvalidation() {
    if (!invalid_) {
        return;
    }
    invalid_ = false;
    if (hoverGestureRecognizer_ && isActive()) {
        updateHover(*hoverGestureRecognizer_, true);
    }
}

void HoverDriver::handleHoverGesture(GestureRecognizer &recognizer) {
    if (&recognizer != hoverGestureRecognizer_.get()) {
        throw std::logic_error("Received updates from an unknown hover gesture recognizer.");
    }
    invalid_ = false;
    updateHover(recognizer, false);
}

void HoverDriver::updateHover(GestureRecognizer &recognizer, bool forced) {
    const auto lifetime = shared_from_this();
    receivedUpdateWhilePointerDisabled_ = false;
    const auto state = recognizer.state();
    if (state == GestureState::Ended || state == GestureState::Cancelled) {
        if (sink_) {
            sink_->driverDidExit();
        }
        return;
    }
    const auto view = recognizer.view();
    const auto arbiter = view ? PointerArbiter::arbiterForView(*view) : nullptr;
    const int pointerState = arbiter ? arbiter->pointerState() : 0;
    if (pointerState == 0) {
        receivedUpdateWhilePointerDisabled_ = true;
        return;
    }
    if (pointerState == 3) {
        if (sink_) {
            sink_->driverDidExit();
        }
        receivedUpdateWhilePointerDisabled_ = true;
        return;
    }
    if (pointerState != 1) {
        return;
    }
    // UiUi's pointer has no altitude, so z is 0.
    const auto location = recognizer.locationInView(view);
    PointerUpdate update;
    update.location = location.value_or(ipr::Point{});
    update.modifiers = recognizer.modifierFlags();
    update.buttonMask = currentButtonMask();
    update.forced = forced;
    update.supportsSystemEffects = true;
    update.force = currentTouchForce();
    update.trackpadFingerDownCount = trackpadFingerDownCount();
    if (sink_) {
        sink_->driverDidIssueUpdate(*this, update);
    }
}

void HoverDriver::handlePressGesture(GestureRecognizer &recognizer) {
    const auto lifetime = shared_from_this();
    const auto view = recognizer.view();
    PointerUpdate update;
    update.location = recognizer.locationInView(view).value_or(ipr::Point{});
    update.modifiers = recognizer.modifierFlags();
    update.buttonMask = currentButtonMask();
    update.forced = false;
    update.supportsSystemEffects = true;
    update.force = currentTouchForce();
    update.trackpadFingerDownCount = trackpadFingerDownCount();
    if (sink_) {
        sink_->driverDidIssueUpdate(*this, update);
    }
}

EventButtonMask HoverDriver::currentButtonMask() const {
    if (!pressGestureRecognizer_) {
        return EventButtonMask::None;
    }
    const auto state = pressGestureRecognizer_->state();
    if (state == GestureState::Possible || state == GestureState::Began || state == GestureState::Changed) {
        return pressGestureRecognizer_->buttonMask();
    }
    return EventButtonMask::None;
}

double HoverDriver::currentTouchForce() const {
    // _allActiveTouches anyObject's force: UiUi's pointer touches report no force.
    return 0;
}

long HoverDriver::trackpadFingerDownCount() const {
    return hoverGestureRecognizer_ ? hoverGestureRecognizer_->trackpadFingerDownCount() : 0;
}

void HoverDriver::setView(const std::shared_ptr<View> &view) {
    const auto lifetime = shared_from_this();
    uninstallFromView(view_.lock());
    view_ = view;
    if (view) {
        installToView(view);
    }
}

void HoverDriver::uninstallFromView(const std::shared_ptr<View> &view) {
    if (!view) {
        return;
    }
    if (hoverGestureRecognizer_) {
        view->removeGestureRecognizer(hoverGestureRecognizer_);
    }
    if (pressGestureRecognizer_) {
        view->removeGestureRecognizer(pressGestureRecognizer_);
    }
}

void HoverDriver::installToView(const std::shared_ptr<View> &view) {
    if (!hoverGestureRecognizer_) {
        hoverGestureRecognizer_ = std::make_shared<PointerInteractionHoverGestureRecognizer>();
        hoverGestureRecognizer_->addTarget(shared_from_this(), &HoverDriver::handleHoverGesture);
    }
    if (!pressGestureRecognizer_) {
        pressGestureRecognizer_ = std::make_shared<PointerInteractionPressGestureRecognizer>();
        pressGestureRecognizer_->addTarget(shared_from_this(), &HoverDriver::handlePressGesture);
    }
    if (sink_) {
        sink_->driverWillAttachHoverGestureRecognizer(*hoverGestureRecognizer_);
    }
    view->addGestureRecognizer(hoverGestureRecognizer_);
    view->addGestureRecognizer(pressGestureRecognizer_);
}

} // namespace uiui::detail::pointerInteraction
