//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Events/Internal/TouchesEvent/TouchesEvent.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Gestures/Internal/GestureDelayedEventComponentDispatcher/GestureDelayedEventComponentDispatcher.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>
#include <unordered_set>

namespace uiui::detail {

void TouchesEvent::clearTouches() {
    touches_.clear();
    gestureTouches_.clear();
    responderTouches_.clear();
}

void TouchesEvent::addTouch(const std::shared_ptr<Touch> &touch, bool forDelayedDelivery) {
    if (std::find(touches_.begin(), touches_.end(), touch) == touches_.end()) {
        touches_.push_back(touch);
    }
    const auto responder = touch->view();
    if (responder) {
        auto *entry = responderTouches(*responder);
        if (!entry) {
            std::erase_if(responderTouches_, [](const auto &value) { return value.weakResponder.expired(); });
            responderTouches_.push_back({responder.get(), responder, {}});
            entry = &responderTouches_.back();
        }
        if (std::find(entry->touches.begin(), entry->touches.end(), touch) == entry->touches.end()) {
            entry->touches.push_back(touch);
        }
    }
    if (forDelayedDelivery || touch->phase() != TouchPhase::Began) {
        for (const auto &recognizer : touch->gestureRecognizers()) {
            addTouchToGestureRecognizer(touch, recognizer);
        }
        return;
    }
    if (responder) {
        addGestureRecognizersFromContainer(responder, touch, false);
    }
}

namespace {
// IsDescendantOfContainer: `view` is `container` or reaches it through its parent containers. (Acting
// parent containers have no UiUi counterpart.).
bool isDescendantOfContainer(const std::shared_ptr<View> &view, const View &container) {
    std::unordered_set<const View *> visited;
    for (auto current = view; current && visited.insert(current.get()).second;
         current = current->parentGestureRecognizerContainer()) {
        if (current.get() == &container) {
            return true;
        }
    }
    return false;
}
} // namespace

void TouchesEvent::collectGestureRecognizersFromContainer(
    const std::shared_ptr<View> &container,
    const std::function<bool(const std::shared_ptr<GestureRecognizer> &)> &body
) const {
    const auto exclusive = exclusiveTouchView_;
    std::unordered_set<const View *> visited;
    for (auto current = container; current && visited.insert(current.get()).second;
         current = current->parentGestureRecognizerContainer()) {
        if (!exclusive || isDescendantOfContainer(exclusive, *current)) {
            for (const auto &recognizer : current->gestureRecognizers()) {
                if (body(recognizer)) {
                    return;
                }
            }
        }
    }
}

bool TouchesEvent::anyInterestedGestureRecognizersForTouchInView(const std::shared_ptr<View> &view) const {
    bool interested = false;
    collectGestureRecognizersFromContainer(view, [&](const auto &recognizer) {
        const auto state = recognizer->state();
        interested =
            recognizer->isEnabled() && (state == GestureState::Possible || state == GestureState::Began ||
                                        state == GestureState::Changed);
        return interested;
    });
    return interested;
}

void TouchesEvent::addGestureRecognizersFromContainer(
    const std::shared_ptr<View> &container, const std::shared_ptr<Touch> &touch, bool forContinuation
) {
    collectGestureRecognizersFromContainer(container, [&](const auto &recognizer) {
        if (!touch->hasGestureRecognizer(*recognizer) && filter_ &&
            filter_(recognizer, touch, forContinuation)) {
            touch->addGestureRecognizer(recognizer);
            addTouchToGestureRecognizer(touch, recognizer);
        }
        return false;
    });
}

void TouchesEvent::addTouchToGestureRecognizer(
    const std::shared_ptr<Touch> &touch, const std::shared_ptr<GestureRecognizer> &recognizer
) {
    auto *entry = gestureTouches(*recognizer);
    if (!entry) {
        std::erase_if(gestureTouches_, [](const auto &value) { return value.weakRecognizer.expired(); });
        gestureTouches_.push_back({recognizer.get(), recognizer, {}});
        entry = &gestureTouches_.back();
    }
    if (std::find(entry->touches.begin(), entry->touches.end(), touch) == entry->touches.end()) {
        entry->touches.push_back(touch);
    }
}

void TouchesEvent::removeTouchFromGestureRecognizer(const Touch &touch, const GestureRecognizer &recognizer) {
    if (auto *entry = gestureTouches(recognizer)) {
        std::erase_if(entry->touches, [&](const auto &value) { return value.get() == &touch; });
    }
}

Touches TouchesEvent::touchesForResponder(const Responder &responder, TouchPhase phase) const {
    Touches touches;
    for (const auto &touch : touchesForResponder(responder)) {
        if (touch->phase() != phase || touch->isDelayed()) {
            continue;
        }
        if ((phase == TouchPhase::Ended || phase == TouchPhase::Cancelled) && touch->terminalPhaseSent_) {
            continue;
        }
        touches.push_back(touch);
    }
    return touches;
}

std::vector<std::shared_ptr<Responder>> TouchesEvent::respondersForWindow(const View *window) const {
    std::vector<std::shared_ptr<Responder>> responders;
    for (const auto &touch : touches_) {
        if (window && touch->root_.lock().get() != window) {
            continue;
        }
        if (auto responder = touch->view();
            responder && std::find(responders.begin(), responders.end(), responder) == responders.end()) {
            responders.push_back(std::move(responder));
        }
    }
    return responders;
}

Touches TouchesEvent::touchesForGesture(const GestureRecognizer &recognizer, TouchPhase phase) const {
    Touches touches;
    if (const auto *entry = gestureTouches(recognizer)) {
        for (const auto &touch : entry->touches) {
            if (touch->phase() == phase) {
                touches.push_back(touch);
            }
        }
    }
    return touches;
}

std::vector<std::shared_ptr<GestureRecognizer>>
TouchesEvent::gestureRecognizersForWindow(const View *window) const {
    std::vector<std::shared_ptr<GestureRecognizer>> recognizers;
    for (const auto &touch : touches_) {
        if (window && touch->root_.lock().get() != window) {
            continue;
        }
        for (auto &recognizer : touch->gestureRecognizers()) {
            if (std::find(recognizers.begin(), recognizers.end(), recognizer) == recognizers.end()) {
                recognizers.push_back(std::move(recognizer));
            }
        }
    }
    return recognizers;
}

bool TouchesEvent::sendEventToGestureRecognizer(GestureRecognizer &recognizer) {
    const auto state = recognizer.state();
    if (state != GestureState::Possible && state != GestureState::Began && state != GestureState::Changed) {
        return false;
    }
    const auto lifetime = recognizer.shared_from_this();
    bool delivered = false;
    if (const auto touches = touchesForGesture(recognizer, TouchPhase::Began); !touches.empty()) {
        recognizer.componentsBegan(touches, *this);
        delivered = true;
    }
    if (const auto touches = touchesForGesture(recognizer, TouchPhase::Moved); !touches.empty()) {
        recognizer.componentsChanged(touches, *this);
        delivered = true;
    }
    if (const auto touches = touchesForGesture(recognizer, TouchPhase::Ended); !touches.empty()) {
        recognizer.componentsEnded(touches, *this);
        delivered = true;
    }
    if (const auto touches = touchesForGesture(recognizer, TouchPhase::Cancelled); !touches.empty()) {
        recognizer.componentsCancelled(touches, *this);
        delivered = true;
    }
    return delivered;
}

void TouchesEvent::gestureRecognizerNoLongerNeedsSendEvent(GestureRecognizer &recognizer) {
    const auto *entry = gestureTouches(recognizer);
    if (!entry) {
        return;
    }
    const auto touches = entry->touches;
    for (const auto &touch : touches) {
        if (touch->phase() == TouchPhase::Began) {
            removeTouchFromGestureRecognizer(*touch, recognizer);
            touch->removeGestureRecognizer(recognizer);
        }
    }
}

void TouchesEvent::removeGestureRecognizer(const GestureRecognizer &recognizer) {
    removeGestureRecognizerFromComponents(recognizer, touchesForGestureRecognizer(recognizer));
    std::erase_if(gestureTouches_, [&](const auto &entry) {
        return entry.recognizer == &recognizer || entry.weakRecognizer.expired();
    });
}

void TouchesEvent::removeGestureRecognizerFromComponents(
    const GestureRecognizer &recognizer, const Touches &touches
) {
    for (const auto &touch : touches) {
        touch->removeGestureRecognizer(recognizer);
        removeTouchFromGestureRecognizer(*touch, recognizer);
    }
}

void TouchesEvent::clearViewForTouch(const std::shared_ptr<Touch> &touch) {
    const auto responder = touch->view();
    touch->setResponder(nullptr);
    if (!responder) {
        return;
    }
    if (auto *entry = responderTouches(*responder)) {
        std::erase(entry->touches, touch);
        if (entry->touches.empty()) {
            std::erase_if(responderTouches_, [&](const auto &value) {
                return value.responder == responder.get();
            });
        }
    }
}

void TouchesEvent::removeTouch(const std::shared_ptr<Touch> &touch) {
    clearViewForTouch(touch);
    for (const auto &recognizer : touch->gestureRecognizers()) {
        touch->removeGestureRecognizer(*recognizer);
        removeTouchFromGestureRecognizer(*touch, *recognizer);
    }
    std::erase(touches_, touch);
}

void TouchesEvent::cancelComponents(const Touches &touches) {
    const auto lifetime = shared_from_this();
    Touches sendingCancelToViewsOf;
    std::vector<std::pair<std::shared_ptr<Touch>, TouchPhase>> phases;
    for (const auto &touch : touches) {
        const bool beganWasDelayed = delayedEventComponentDispatcher_ &&
                                     delayedEventComponentDispatcher_->touchesBeganWasDelayedForTouch(*touch);
        if (!beganWasDelayed && touch->phase() != TouchPhase::Began) {
            sendingCancelToViewsOf.push_back(touch);
        }
        phases.push_back({touch, touch->phase()});
    }
    EventDispatcher::cancelViewProcessingOfTouchesOrPresses(touches, *this, sendingCancelToViewsOf);
    for (const auto &[touch, phase] : phases) {
        touch->phase_ = phase;
    }
    for (const auto &touch : touches) {
        for (const auto &recognizer : touch->gestureRecognizers()) {
            recognizer->touchWasCancelled(*touch);
        }
        if (delayedEventComponentDispatcher_) {
            delayedEventComponentDispatcher_->removeTouch(*touch);
        }
    }
}

std::shared_ptr<TouchesEvent> TouchesEvent::cloneEvent() const {
    auto clone = std::make_shared<TouchesEvent>(identifier_);
    clone->timestamp_ = timestamp_;
    clone->deliveryTimestamp_ = deliveryTimestamp_;
    clone->buttonMask_ = buttonMask_;
    clone->modifierFlags_ = modifierFlags_;
    clone->touches_ = touches_;
    clone->gestureTouches_ = gestureTouches_;
    clone->responderTouches_ = responderTouches_;
    return clone;
}

} // namespace uiui::detail
