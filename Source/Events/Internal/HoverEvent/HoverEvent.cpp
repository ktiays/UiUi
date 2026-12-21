//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Events/Internal/HoverEvent/HoverEvent.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Gestures/Internal/GestureNode/GestureNode.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>

namespace uiui::detail {
namespace {
using RecognizerSet = std::vector<std::weak_ptr<GestureRecognizer>>;

bool contains(const RecognizerSet &set, const GestureRecognizer &recognizer) {
    return std::any_of(set.begin(), set.end(), [&](const auto &weak) {
        return weak.lock().get() == &recognizer;
    });
}

void add(RecognizerSet &set, const std::shared_ptr<GestureRecognizer> &recognizer) {
    if (!contains(set, *recognizer)) {
        set.push_back(recognizer);
    }
}

void remove(RecognizerSet &set, const GestureRecognizer &recognizer) {
    std::erase_if(set, [&](const auto &weak) {
        const auto strong = weak.lock();
        return !strong || strong.get() == &recognizer;
    });
}

std::vector<std::shared_ptr<GestureRecognizer>> strong(const RecognizerSet &set) {
    std::vector<std::shared_ptr<GestureRecognizer>> result;
    for (const auto &weak : set) {
        if (auto recognizer = weak.lock()) {
            result.push_back(std::move(recognizer));
        }
    }
    return result;
}

bool terminal(GestureState state) {
    return state == GestureState::Ended || state == GestureState::Cancelled || state == GestureState::Failed;
}
} // namespace

HoverTouchDeliveryTable::HoverTouchDeliveryTable(std::shared_ptr<Touch> touch) : touch_(std::move(touch)) {}

std::vector<std::shared_ptr<GestureRecognizer>> HoverTouchDeliveryTable::gestureRecognizers() const {
    auto result = strong(beginningGestureRecognizers_);
    for (const auto *set : {&updatingGestureRecognizers_, &exitingGestureRecognizers_}) {
        for (auto &recognizer : strong(*set)) {
            if (std::find(result.begin(), result.end(), recognizer) == result.end()) {
                result.push_back(std::move(recognizer));
            }
        }
    }
    return result;
}

TouchPhase HoverTouchDeliveryTable::updateGestureRecognizerForDelivery(const GestureRecognizer &recognizer) {
    if (contains(exitingGestureRecognizers_, recognizer)) {
        remove(exitingGestureRecognizers_, recognizer);
        return TouchPhase::RegionExited;
    }
    if (contains(updatingGestureRecognizers_, recognizer)) {
        return TouchPhase::RegionMoved;
    }
    if (contains(beginningGestureRecognizers_, recognizer)) {
        for (const auto &weak : beginningGestureRecognizers_) {
            if (const auto strongRecognizer = weak.lock(); strongRecognizer.get() == &recognizer) {
                remove(beginningGestureRecognizers_, recognizer);
                add(updatingGestureRecognizers_, strongRecognizer);
                break;
            }
        }
        return TouchPhase::RegionEntered;
    }
    return TouchPhase::Stationary;
}

void HoverTouchDeliveryTable::removeGestureRecognizer(const GestureRecognizer &recognizer) {
    remove(beginningGestureRecognizers_, recognizer);
    remove(updatingGestureRecognizers_, recognizer);
    remove(exitingGestureRecognizers_, recognizer);
}

void HoverTouchDeliveryTable::cancelAllGestureRecognizers() {
    const auto recognizers = gestureRecognizers();
    beginningGestureRecognizers_.clear();
    updatingGestureRecognizers_.clear();
    exitingGestureRecognizers_.clear();
    for (const auto &recognizer : recognizers) {
        recognizer->node_->abort();
    }
}

void HoverTouchDeliveryTable::updateForEvent(HoverEvent &event, bool forcingHitTest) {
    const auto previousResponder = touch_->view();
    const auto phase = touch_->phase();
    const bool hovering = phase == TouchPhase::RegionEntered || phase == TouchPhase::RegionMoved;
    const auto hitTestView = hovering ? touch_->rehitTest() : nullptr;
    const bool responderChanged = hovering && previousResponder != hitTestView;
    bool rebuild = true;
    if (!forcingHitTest && !responderChanged) {
        // UIKit also rebuilds in SpringBoard's system gesture window when only hover recognizers are
        // delivered to; that branch has no UiUi counterpart.
        rebuild = strong(beginningGestureRecognizers_).empty() && strong(updatingGestureRecognizers_).empty();
    }
    if (phase == TouchPhase::RegionExited) {
        for (const auto &recognizer : strong(updatingGestureRecognizers_)) {
            add(exitingGestureRecognizers_, recognizer);
        }
        updatingGestureRecognizers_.clear();
        return;
    }
    if (!rebuild || !hovering) {
        return;
    }
    touch_->setResponder(hitTestView);
    exitingGestureRecognizers_.clear();
    // The recognizers under the pointer.
    std::vector<std::shared_ptr<GestureRecognizer>> underPointer;
    const bool pointerLocked = event.isPointerLocked();
    for (auto container = hitTestView; container; container = container->superview()) {
        for (const auto &recognizer : container->gestureRecognizers()) {
            if (!recognizer->isEnabled() || terminal(recognizer->state()) ||
                (pointerLocked && !recognizer->wantsHoverEventsWhilePointerIsLocked())) {
                continue;
            }
            underPointer.push_back(recognizer);
            if (!contains(updatingGestureRecognizers_, *recognizer) &&
                event.shouldReceiveTouch(recognizer, touch_)) {
                add(beginningGestureRecognizers_, recognizer);
            }
        }
    }
    const auto isUnderPointer = [&](const std::shared_ptr<GestureRecognizer> &recognizer) {
        return std::find(underPointer.begin(), underPointer.end(), recognizer) != underPointer.end();
    };
    const auto beginning = strong(beginningGestureRecognizers_);
    if (!beginning.empty()) {
        std::vector<std::shared_ptr<GestureRecognizer>> exiting;
        for (const auto &began : beginning) {
            for (const auto &updating : strong(updatingGestureRecognizers_)) {
                if (isUnderPointer(updating)) {
                    if (!updating->canBePreventedBy(began)) {
                        continue;
                    }
                    if (!uiui::isDescendantOfContainer(began->view(), updating->view(), nullptr)) {
                        continue;
                    }
                }
                if (std::find(exiting.begin(), exiting.end(), updating) == exiting.end()) {
                    exiting.push_back(updating);
                }
            }
        }
        for (const auto &recognizer : exiting) {
            remove(updatingGestureRecognizers_, *recognizer);
            add(exitingGestureRecognizers_, recognizer);
        }
        return;
    }
    for (const auto &recognizer : strong(updatingGestureRecognizers_)) {
        if (!isUnderPointer(recognizer)) {
            add(exitingGestureRecognizers_, recognizer);
        }
    }
    for (const auto &recognizer : strong(exitingGestureRecognizers_)) {
        remove(updatingGestureRecognizers_, *recognizer);
    }
}

HoverEvent::HoverEvent(uint64_t identifier) : identifier_(identifier) {
    type_ = EventType::Hover;
}

void HoverEvent::setHoverTouch(std::shared_ptr<Touch> touch) {
    if (!touch) {
        return;
    }
    if (hoverTouch_ != touch) {
        deliveryTable_.reset();
    }
    hoverTouch_ = std::move(touch);
    touches_ = {hoverTouch_};
}

void HoverEvent::removeHoverTouch() {
    hoverTouch_.reset();
    touches_.clear();
    deliveryTable_.reset();
}

void HoverEvent::addHasOutstandingUpdateTouch(const std::shared_ptr<Touch> &touch) {
    if (std::find(touchesWithOutstandingUpdates_.begin(), touchesWithOutstandingUpdates_.end(), touch) ==
        touchesWithOutstandingUpdates_.end()) {
        touchesWithOutstandingUpdates_.push_back(touch);
    }
}

HoverTouchDeliveryTable &HoverEvent::deliveryTableByTouchCreateIfNeeded(const std::shared_ptr<Touch> &touch) {
    if (!deliveryTable_ || deliveryTable_->touch() != touch) {
        deliveryTable_ = std::make_unique<HoverTouchDeliveryTable>(touch);
    }
    return *deliveryTable_;
}

// UiUi's event belongs to one window, so the window's hover touches are the event's.
void HoverEvent::setNeedsUpdateForWindow(const View *, bool forcingHitTest) {
    if (const auto touch = hoverTouch_) {
        deliveryTableByTouchCreateIfNeeded(touch).updateForEvent(*this, forcingHitTest);
    }
}

void HoverEvent::setPointerLocked(bool locked) {
    if (pointerLocked_ == locked) {
        return;
    }
    pointerLocked_ = locked;
    cancelAllGestureRecognizers();
}

void HoverEvent::cancelAllGestureRecognizers() {
    if (deliveryTable_) {
        deliveryTable_->cancelAllGestureRecognizers();
    }
}

void HoverEvent::cancelAllGestureRecognizersAndRemoveAllHoverTouches() {
    cancelAllGestureRecognizers();
    removeHoverTouch();
}

Touches HoverEvent::touchesForGestureRecognizer(const GestureRecognizer &recognizer) const {
    Touches touches;
    for (const auto &[identifier, weak] : recognizer.activeTouches_) {
        if (auto touch = weak.lock()) {
            touches.push_back(std::move(touch));
        }
    }
    return touches;
}

std::vector<std::shared_ptr<GestureRecognizer>> HoverEvent::gestureRecognizersForWindow(const View *) const {
    if (!hoverTouch_ || !deliveryTable_ || deliveryTable_->touch() != hoverTouch_) {
        return {};
    }
    return deliveryTable_->gestureRecognizers();
}

bool HoverEvent::sendEventToGestureRecognizer(GestureRecognizer &recognizer) {
    const auto lifetime = shared_from_this();
    Touches entered;
    Touches moved;
    Touches exited;
    if (deliveryTable_) {
        switch (deliveryTable_->updateGestureRecognizerForDelivery(recognizer)) {
            case TouchPhase::RegionExited:
                exited.push_back(deliveryTable_->touch());
                break;
            case TouchPhase::RegionMoved:
                moved.push_back(deliveryTable_->touch());
                break;
            case TouchPhase::RegionEntered:
                entered.push_back(deliveryTable_->touch());
                break;
            default:
                break;
        }
    }
    if (!entered.empty()) {
        recognizer.componentsBegan(entered, *this);
    }
    if (!moved.empty()) {
        const auto active = touchesForGestureRecognizer(recognizer);
        const bool intersects = std::any_of(
            touchesWithOutstandingUpdates_.begin(),
            touchesWithOutstandingUpdates_.end(),
            [&](const auto &touch) { return std::find(active.begin(), active.end(), touch) != active.end(); }
        );
        if (intersects || (active.empty() && !touchesWithOutstandingUpdates_.empty())) {
            recognizer.componentsChanged(moved, *this);
        }
    }
    if (!exited.empty()) {
        recognizer.componentsEnded(exited, *this);
    }
    return true;
}

void HoverEvent::gestureRecognizerNoLongerNeedsSendEvent(GestureRecognizer &recognizer) {
    for (const auto &touch : touchesForGestureRecognizer(recognizer)) {
        removeTouchFromGestureRecognizer(*touch, recognizer);
    }
}

void HoverEvent::removeGestureRecognizer(const GestureRecognizer &recognizer) {
    for (const auto &touch : touchesForGestureRecognizer(recognizer)) {
        removeTouchFromGestureRecognizer(*touch, recognizer);
    }
    // The table also forgets a recognizer that has not received the touch yet (UIKit's recognizers have
    // no active touch before their first delivery, so their removal reaches the table only through a
    // later delivery or the table's end; UiUi's tables hold recognizers weakly and drop them here).
    if (deliveryTable_) {
        deliveryTable_->removeGestureRecognizer(recognizer);
    }
}

void HoverEvent::removeGestureRecognizersSendingCancelledEvent(
    const std::vector<std::shared_ptr<GestureRecognizer>> &recognizers
) {
    const auto lifetime = shared_from_this();
    for (const auto &recognizer : recognizers) {
        const auto touches = touchesForGestureRecognizer(*recognizer);
        recognizer->componentsCancelled(touches, *this);
        for (const auto &touch : touches) {
            removeTouchFromGestureRecognizer(*touch, *recognizer);
        }
    }
}

void HoverEvent::removeTouchFromGestureRecognizer(const Touch &touch, const GestureRecognizer &recognizer) {
    if (deliveryTable_ && deliveryTable_->touch().get() == &touch) {
        deliveryTable_->removeGestureRecognizer(recognizer);
    }
}

} // namespace uiui::detail
