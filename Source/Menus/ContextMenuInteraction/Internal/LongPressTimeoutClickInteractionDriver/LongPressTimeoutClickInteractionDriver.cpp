//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenuInteraction/Internal/LongPressTimeoutClickInteractionDriver/LongPressTimeoutClickInteractionDriver.h"
#include "UiUi/Views/View/View.h"

namespace uiui::detail::contextMenu {

std::shared_ptr<LongPressTimeoutClickInteractionDriver> LongPressTimeoutClickInteractionDriver::create() {
    std::shared_ptr<LongPressTimeoutClickInteractionDriver> driver(
        new LongPressTimeoutClickInteractionDriver()
    );
    for (const bool pointer : {false, true}) {
        auto gesture = std::make_shared<TouchDurationObservingGestureRecognizer>(pointer);
        gesture->addTarget(driver, &LongPressTimeoutClickInteractionDriver::handleGestureRecognizer);
        driver->gestureRecognizers_.push_back(std::move(gesture));
    }
    return driver;
}

void LongPressTimeoutClickInteractionDriver::setView(const std::shared_ptr<View> &view) {
    if (view == view_.lock()) {
        return;
    }
    cancelInteraction();
    for (const auto &gesture : gestureRecognizers_) {
        if (const auto previous = gesture->view()) {
            previous->removeGestureRecognizer(gesture);
        }
    }
    view_ = view;
    if (view) {
        for (const auto &gesture : gestureRecognizers_) {
            view->addGestureRecognizer(gesture);
        }
    }
}

std::optional<ipr::Point>
LongPressTimeoutClickInteractionDriver::locationInCoordinateSpace(const std::shared_ptr<View> &space) const {
    const auto owner = view();
    if (!owner) {
        return ipr::Point{};
    }
    const auto gesture = activeGesture_ ? activeGesture_ : lastGesture_;
    if (!gesture) {
        return std::nullopt;
    }
    const auto location = gesture->locationInView(owner);
    if (!location) {
        return std::nullopt;
    }
    return space ? owner->convertPointToView(*location, space) : location;
}

void LongPressTimeoutClickInteractionDriver::cancelInteraction() {
    const bool wasApproved = approved_;
    activeGesture_.reset();
    highlightProgress_ = 0;
    approved_ = false;
    clickedDownSent_ = false;
    clickedUpSent_ = false;
    for (const auto &gesture : gestureRecognizers_) {
        gesture->setEnabled(false);
        gesture->setEnabled(true);
    }
    if (wasApproved && !endedSent_) {
        endedSent_ = true;
        if (const auto delegate = delegate_.lock()) {
            delegate->clickDriverDidPerformEvent(*this, ClickInteractionDriverEvent::Ended);
        }
    }
}

void LongPressTimeoutClickInteractionDriver::finishActiveGesture(bool emitEnded) {
    activeGesture_.reset();
    highlightProgress_ = 0;
    const bool shouldEmitEnded = emitEnded && approved_ && !endedSent_;
    approved_ = false;
    clickedDownSent_ = false;
    clickedUpSent_ = false;
    if (shouldEmitEnded) {
        endedSent_ = true;
        if (const auto delegate = delegate_.lock()) {
            delegate->clickDriverDidPerformEvent(*this, ClickInteractionDriverEvent::Ended);
        }
    }
}

void LongPressTimeoutClickInteractionDriver::handleGestureRecognizer(
    TouchDurationObservingGestureRecognizer &gesture
) {
    const auto state = gesture.state();
    if (state == GestureState::Began) {
        if (activeGesture_ && activeGesture_.get() != &gesture) {
            return;
        }
        const auto delegate = delegate_.lock();
        if (!delegate) {
            gesture.setEnabled(false);
            gesture.setEnabled(true);
            return;
        }
        const auto strongGesture =
            std::static_pointer_cast<TouchDurationObservingGestureRecognizer>(gesture.shared_from_this());
        activeGesture_ = strongGesture;
        lastGesture_ = strongGesture;
        approved_ = false;
        clickedDownSent_ = false;
        clickedUpSent_ = false;
        endedSent_ = false;
        highlightProgress_ = gesture.highlightProgress();

        const auto weak = weak_from_this();
        delegate->clickDriverShouldBegin(
            *this,
            [weak, weakGesture = std::weak_ptr(strongGesture)](ClickInteractionDriverBeginResult result) {
                const auto self =
                    std::static_pointer_cast<LongPressTimeoutClickInteractionDriver>(weak.lock());
                const auto targetGesture = weakGesture.lock();
                if (!self || !targetGesture || self->activeGesture_ != targetGesture) {
                    return;
                }
                if (result == ClickInteractionDriverBeginResult::Cancel) {
                    self->activeGesture_.reset();
                    self->highlightProgress_ = 0;
                    targetGesture->setEnabled(false);
                    targetGesture->setEnabled(true);
                    return;
                }
                self->approved_ = true;
                self->highlightProgress_ = targetGesture->highlightProgress();
                if (const auto target = self->delegate_.lock()) {
                    target->clickDriverDidUpdateHighlightProgress(*self, self->highlightProgress_);
                }
            }
        );
        return;
    }

    if (activeGesture_.get() != &gesture) {
        return;
    }

    if (state == GestureState::Changed) {
        if (!approved_) {
            return;
        }
        highlightProgress_ = gesture.highlightProgress();
        const auto delegate = delegate_.lock();
        if (!delegate) {
            return;
        }
        delegate->clickDriverDidUpdateHighlightProgress(*this, highlightProgress_);
        if (gesture.hasClickedDown() && !clickedDownSent_) {
            clickedDownSent_ = true;
            delegate->clickDriverDidPerformEvent(*this, ClickInteractionDriverEvent::ClickedDown);
        }
        if (gesture.readyToPresent() && !clickedUpSent_) {
            clickedUpSent_ = true;
            delegate->clickDriverDidPerformEvent(*this, ClickInteractionDriverEvent::ClickedUp);
        }
        return;
    }

    if (state == GestureState::Ended) {
        if (approved_ && gesture.readyToPresent() && !clickedUpSent_) {
            if (const auto delegate = delegate_.lock()) {
                if (!clickedDownSent_) {
                    clickedDownSent_ = true;
                    delegate->clickDriverDidPerformEvent(*this, ClickInteractionDriverEvent::ClickedDown);
                }
                clickedUpSent_ = true;
                delegate->clickDriverDidPerformEvent(*this, ClickInteractionDriverEvent::ClickedUp);
            }
        }
        finishActiveGesture(true);
        return;
    }

    if (state == GestureState::Cancelled || state == GestureState::Failed) {
        finishActiveGesture(true);
    }
}

} // namespace uiui::detail::contextMenu
