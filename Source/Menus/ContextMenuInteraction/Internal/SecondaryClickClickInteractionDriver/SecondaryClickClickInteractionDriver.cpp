//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenuInteraction/Internal/SecondaryClickClickInteractionDriver/SecondaryClickClickInteractionDriver.h"
#include "UiUi/Views/View/View.h"

namespace uiui::detail::contextMenu {

std::shared_ptr<SecondaryClickClickInteractionDriver> SecondaryClickClickInteractionDriver::create() {
    std::shared_ptr<SecondaryClickClickInteractionDriver> driver(new SecondaryClickClickInteractionDriver());
    driver->gestureRecognizer_ = std::make_shared<SecondaryClickDriverGestureRecognizer>();
    driver->gestureRecognizer_->addTarget(
        driver, &SecondaryClickClickInteractionDriver::handleGestureRecognizer
    );
    driver->gestureRecognizer_->setDelegate(driver);
    return driver;
}

void SecondaryClickClickInteractionDriver::setView(const std::shared_ptr<View> &view) {
    if (view == view_.lock()) {
        return;
    }
    if (const auto previous = gestureRecognizer_->view()) {
        previous->removeGestureRecognizer(gestureRecognizer_);
    }
    view_ = view;
    if (view) {
        view->addGestureRecognizer(gestureRecognizer_);
    }
}

std::optional<ipr::Point>
SecondaryClickClickInteractionDriver::locationInCoordinateSpace(const std::shared_ptr<View> &space) const {
    const auto owner = view();
    if (!owner) {
        return ipr::Point{};
    }
    const auto location = gestureRecognizer_->locationInView(owner);
    if (!location) {
        return std::nullopt;
    }
    return space ? owner->convertPointToView(*location, space) : location;
}

void SecondaryClickClickInteractionDriver::cancelInteraction() {
    gestureRecognizer_->setEnabled(false);
    gestureRecognizer_->setEnabled(true);
}

bool SecondaryClickClickInteractionDriver::shouldBeRequiredToFailBy(
    const GestureRecognizer &recognizer, const GestureRecognizer &other
) {
    if (&recognizer != gestureRecognizer_.get() ||
        !dynamic_cast<const ContextualMenuGestureRecognizer *>(&other)) {
        return false;
    }
    const auto view = recognizer.view();
    const auto otherView = other.view();
    return view && otherView && (view == otherView || view->isDescendantOfView(otherView));
}

void SecondaryClickClickInteractionDriver::handleGestureRecognizer() {
    const auto state = gestureRecognizer_->state();
    if (state == GestureState::Began) {
        attemptSecondaryClick();
    } else if (state == GestureState::Cancelled) {
        if (const auto delegate = delegate_.lock()) {
            delegate->clickDriverDidPerformEvent(*this, ClickInteractionDriverEvent::Ended);
        }
    }
}

void SecondaryClickClickInteractionDriver::attemptSecondaryClick() {
    const auto delegate = delegate_.lock();
    if (!delegate) {
        return;
    }
    const auto weak = weak_from_this();
    delegate->clickDriverShouldBegin(*this, [weak](ClickInteractionDriverBeginResult result) {
        const auto self = std::static_pointer_cast<SecondaryClickClickInteractionDriver>(weak.lock());
        if (!self) {
            return;
        }
        if (result == ClickInteractionDriverBeginResult::Cancel) {
            self->cancelInteraction();
            return;
        }
        if (const auto target = self->delegate_.lock()) {
            target->clickDriverDidPerformEvent(*self, ClickInteractionDriverEvent::ClickedDown);
        }
    });
}

} // namespace uiui::detail::contextMenu
