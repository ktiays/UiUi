//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/Internal/GestureDelayedEventComponentDispatcher/GestureDelayedEventComponentDispatcher.h"
#include "UiUi/Events/Internal/TouchesEvent/TouchesEvent.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>
#include <unordered_set>

namespace uiui::detail {

namespace {
// A UITouch that took the touch's state (_loadStateFromTouch:). UiUi copies the whole touch; only the
// loaded fields are ever read back (Touch::loadStateFromTouch).
std::shared_ptr<Touch> touchWithStateOf(const Touch &touch) {
    return std::make_shared<Touch>(touch);
}

bool hasEventReceivingWindow(const std::shared_ptr<View> &responder, const std::shared_ptr<View> &root) {
    if (!root) {
        return false;
    }
    auto top = responder;
    while (const auto parent = top->superview()) {
        top = parent;
    }
    return top == root;
}

// The responder chain of `responder` when a delivery begins (Event::nextResponder).
std::vector<std::shared_ptr<Responder>> responderChain(const std::shared_ptr<Responder> &responder) {
    std::vector<std::shared_ptr<Responder>> route;
    std::unordered_set<const Responder *> visited;
    for (auto current = responder; current && visited.insert(current.get()).second;
         current = current->nextResponder()) {
        route.push_back(current);
    }
    return route;
}
} // namespace

std::shared_ptr<GestureDelayedTouch> GestureDelayedTouch::copy() const {
    auto result = std::make_shared<GestureDelayedTouch>();
    result->touch = touch;
    result->event = event;
    result->stateWhenDelayed = touchWithStateOf(*stateWhenDelayed);
    result->clonedForSecondDelivery = clonedForSecondDelivery;
    return result;
}

void GestureDelayedTouch::saveCurrentTouchState() {
    stateWhenDelivered = touchWithStateOf(*touch);
}

TouchPhase GestureDelayedTouch::phaseForDelivery() const {
    return (clonedForSecondDelivery ? stateWhenDelivered : stateWhenDelayed)->phase();
}

double GestureDelayedTouch::timestampForDelivery() const {
    return (clonedForSecondDelivery ? stateWhenDelivered : stateWhenDelayed)->timestamp();
}

std::shared_ptr<GestureDelayedTouch> GestureDelayedEventComponentDispatcher::delayedTouchForUITouch(
    const Touch &touch, const std::vector<std::shared_ptr<GestureDelayedTouch>> &list
) {
    for (const auto &delayedTouch : list) {
        if (delayedTouch->touch.get() == &touch) {
            return delayedTouch;
        }
    }
    return nullptr;
}

std::shared_ptr<GestureDelayedTouch> GestureDelayedEventComponentDispatcher::delayedTouchForTouch(
    const std::shared_ptr<Touch> &touch, const TouchesEvent &event
) {
    auto delayedTouch = delayedTouchForUITouch(*touch, delayedTouches_);
    if (!delayedTouch) {
        delayedTouch = std::make_shared<GestureDelayedTouch>();
        delayedTouch->event = event.cloneEvent();
        delayedTouch->touch = touch;
        delayedTouch->stateWhenDelayed = touchWithStateOf(*touch);
        delayedTouches_.push_back(delayedTouch);
    }
    ++delayedTouch->delayCount;
    touch->isDelayed_ = true;
    return delayedTouch;
}

void GestureDelayedEventComponentDispatcher::enqueueDelayedTouchToSend(
    const std::shared_ptr<GestureDelayedTouch> &delayedTouch
) {
    if (delayedTouch->delayCount >= 1) {
        --delayedTouch->delayCount;
    }
    if (delayedTouch->delayCount != 0) {
        return;
    }
    if (delayedTouch->touch->isDelayed() &&
        !delayedTouchForUITouch(*delayedTouch->touch, delayedTouchesToSend_)) {
        delayedTouchesToSend_.push_back(delayedTouch);
    }
    std::erase(delayedTouches_, delayedTouch);
}

void GestureDelayedEventComponentDispatcher::removeDelayedTouch(
    const std::shared_ptr<GestureDelayedTouch> &delayedTouch
) {
    if (delayedTouch->delayCount >= 1) {
        --delayedTouch->delayCount;
    }
    if (delayedTouch->delayCount != 0) {
        return;
    }
    delayedTouch->touch->isDelayed_ = false;
    delayedTouch->touch->isFirstTouchForView_ = false;
    std::erase(delayedTouches_, delayedTouch);
}

void GestureDelayedEventComponentDispatcher::removeDelayedTouchesToSend(
    const std::vector<std::shared_ptr<GestureDelayedTouch>> &delayedTouches
) {
    for (const auto &delayedTouch : delayedTouches) {
        delayedTouch->touch->isDelayed_ = false;
        delayedTouch->touch->isFirstTouchForView_ = false;
        std::erase(delayedTouchesToSend_, delayedTouch);
    }
}

void GestureDelayedEventComponentDispatcher::sendDelayedTouches() {
    if (delayedTouchesToSend_.empty()) {
        return;
    }
    // A touch cancelled before its saved began was sent is dropped; one that changed since it was delayed
    // gets a copy that delivers its current state after the saved one.
    std::vector<std::shared_ptr<GestureDelayedTouch>> secondDeliveries;
    std::vector<std::shared_ptr<GestureDelayedTouch>> dropped;
    for (const auto &delayedTouch : delayedTouchesToSend_) {
        const auto livePhase = delayedTouch->touch->phase();
        const auto savedPhase = delayedTouch->stateWhenDelayed->phase();
        if (livePhase == TouchPhase::Cancelled && savedPhase == TouchPhase::Began) {
            dropped.push_back(delayedTouch);
            continue;
        }
        if (livePhase == savedPhase) {
            continue;
        }
        if (livePhase == TouchPhase::Stationary &&
            delayedTouch->touch->location_.x == delayedTouch->stateWhenDelayed->location_.x &&
            delayedTouch->touch->location_.y == delayedTouch->stateWhenDelayed->location_.y) {
            continue;
        }
        auto copy = delayedTouch->copy();
        copy->clonedForSecondDelivery = true;
        copy->saveCurrentTouchState();
        // A Stationary touch is delivered as Moved. (The hover phases UIKit maps to Ended have no UiUi
        // counterpart.)
        if (copy->stateWhenDelivered->phase() == TouchPhase::Stationary) {
            copy->stateWhenDelivered->phase_ = TouchPhase::Moved;
        }
        secondDeliveries.push_back(std::move(copy));
    }
    delayedTouchesToSend_.insert(
        delayedTouchesToSend_.end(), secondDeliveries.begin(), secondDeliveries.end()
    );
    if (!dropped.empty()) {
        removeDelayedTouchesToSend(dropped);
    }


    // Each touch shows the state it is delivered in; the queue is split into runs of one phase.
    std::vector<std::vector<std::shared_ptr<GestureDelayedTouch>>> runs;
    for (const auto &delayedTouch : delayedTouchesToSend_) {
        delayedTouch->touch->isDelayed_ = false;
        if (!delayedTouch->clonedForSecondDelivery) {
            delayedTouch->saveCurrentTouchState();
            delayedTouch->touch->loadStateFromTouch(*delayedTouch->stateWhenDelayed);
        }
        if (runs.empty() || runs.back().back()->phaseForDelivery() != delayedTouch->phaseForDelivery()) {
            runs.emplace_back();
        }
        runs.back().push_back(delayedTouch);
    }
    delayedTouchesToSend_.clear();

    for (const auto &run : runs) {
        struct ResponderDelivery {
            std::shared_ptr<View> responder;
            std::shared_ptr<TouchesEvent> event;
            Touches touches;
        };

        std::vector<ResponderDelivery> deliveries;
        for (const auto &delayedTouch : run) {
            const auto &touch = delayedTouch->touch;
            if (delayedTouch->clonedForSecondDelivery) {
                touch->loadStateFromTouch(*delayedTouch->stateWhenDelivered);
                touch->responder_ = delayedTouch->stateWhenDelayed->responder_;
                touch->root_ = delayedTouch->stateWhenDelayed->root_;
                delayedTouch->stateWhenDelayed->phase_ = touch->phase_;
            }
            const auto responder = touch->view();
            if (!responder || !hasEventReceivingWindow(responder, touch->root_.lock())) {
                continue;
            }
            auto delivery = std::find_if(deliveries.begin(), deliveries.end(), [&](const auto &value) {
                return value.responder == responder;
            });
            if (delivery == deliveries.end()) {
                deliveries.push_back({responder, delayedTouch->event, {}});
                delivery = std::prev(deliveries.end());
            }
            if (std::find(delivery->touches.begin(), delivery->touches.end(), touch) ==
                delivery->touches.end()) {
                delivery->touches.push_back(touch);
            }
        }
        for (const auto &delivery : deliveries) {
            auto &event = *delivery.event;
            for (const auto &touch : delivery.touches) {
                event.addTouch(touch, true);
            }
            event.route_ = responderChain(delivery.responder);
            event.deliveryTimestamp_ = std::max(event.timestamp(), currentTime_);
            switch (delivery.touches.front()->phase()) {
                case TouchPhase::Began:
                    delivery.responder->touchesBegan(delivery.touches, event);
                    break;
                case TouchPhase::Moved:
                    delivery.responder->touchesMoved(delivery.touches, event);
                    break;
                case TouchPhase::Ended:
                    delivery.responder->touchesEnded(delivery.touches, event);
                    break;
                case TouchPhase::Cancelled:
                    delivery.responder->touchesCancelled(delivery.touches, event);
                    break;
                case TouchPhase::Stationary:
                case TouchPhase::RegionEntered:
                case TouchPhase::RegionMoved:
                case TouchPhase::RegionExited:
                    break;
            }
        }
    }

    // The touches take their current state back; a touch delivered as Ended has its terminal phase sent.
    for (const auto &run : runs) {
        for (const auto &delayedTouch : run) {
            const auto &touch = delayedTouch->touch;
            if (delayedTouch->clonedForSecondDelivery) {
                if (touch->phase() == TouchPhase::Ended) {
                    touch->terminalPhaseSent_ = true;
                }
                continue;
            }
            touch->loadStateFromTouch(*delayedTouch->stateWhenDelivered);
            const bool canBeConsideredForSentTouchesEnded =
                touch->type() != PointerKind::Mouse || touch->phase() != TouchPhase::Began;
            if (delayedTouch->phaseForDelivery() == TouchPhase::Ended && canBeConsideredForSentTouchesEnded) {
                touch->terminalPhaseSent_ = true;
            }
        }
    }
}

void GestureDelayedEventComponentDispatcher::cancelDelayedTouches(
    const std::vector<std::shared_ptr<GestureDelayedTouch>> &delayedTouches,
    const Touches &touches,
    TouchesEvent &event
) {
    std::vector<std::pair<std::shared_ptr<Touch>, TouchPhase>> phases;
    Touches delayed;
    for (const auto &delayedTouch : delayedTouches) {
        const auto &touch = delayedTouch->touch;
        phases.push_back({touch, touch->phase()});
        touch->loadStateFromTouch(*delayedTouch->stateWhenDelayed);
        delayed.push_back(touch);
    }
    Touches cancelled;
    const auto collect = [&](const Touches &candidates) {
        for (const auto &touch : candidates) {
            if (touch->view() && std::find(cancelled.begin(), cancelled.end(), touch) == cancelled.end()) {
                cancelled.push_back(touch);
            }
        }
    };
    collect(touches);
    collect(delayed);
    if (!cancelled.empty()) {
        event.cancelComponents(cancelled);
    }
    for (const auto &[touch, phase] : phases) {
        touch->phase_ = phase;
    }
}

bool GestureDelayedEventComponentDispatcher::touchesBeganWasDelayedForTouch(const Touch &touch) const {
    auto delayedTouch = delayedTouchForUITouch(touch, delayedTouches_);
    if (!delayedTouch) {
        delayedTouch = delayedTouchForUITouch(touch, delayedTouchesToSend_);
    }
    return delayedTouch && touch.isDelayed() && delayedTouch->stateWhenDelayed->phase() == TouchPhase::Began;
}

void GestureDelayedEventComponentDispatcher::removeTouch(const Touch &touch) {
    while (const auto delayedTouch = delayedTouchForUITouch(touch, delayedTouchesToSend_)) {
        removeDelayedTouchesToSend({delayedTouch});
    }
}

} // namespace uiui::detail
