//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Events/Event.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include <algorithm>

namespace uiui {
std::shared_ptr<Window> Touch::window() const {
    return std::dynamic_pointer_cast<Window>(root_.lock());
}

std::optional<ipr::Point> Touch::locationInView(const std::shared_ptr<View> &view) const {
    auto root = root_.lock();
    if (!root) {
        return std::nullopt;
    }
    return view ? root->convertPointToView(location_, view) : location_;
}

std::optional<ipr::Point> Touch::previousLocationInView(const std::shared_ptr<View> &view) const {
    auto root = root_.lock();
    if (!root) {
        return std::nullopt;
    }
    return view ? root->convertPointToView(previousLocation_, view) : previousLocation_;
}

std::vector<std::shared_ptr<GestureRecognizer>> Touch::gestureRecognizers() const {
    std::vector<std::shared_ptr<GestureRecognizer>> recognizers;
    for (const auto &weak : gestureRecognizers_) {
        if (auto recognizer = weak.lock()) {
            recognizers.push_back(std::move(recognizer));
        }
    }
    return recognizers;
}

PointerEvent Touch::pointerEvent() const {
    PointerEvent sample;
    sample.identifier = identifier_;
    switch (phase_) {
        case TouchPhase::Began:
            sample.phase = PointerPhase::Began;
            break;
        case TouchPhase::Moved:
        case TouchPhase::Stationary:
        case TouchPhase::RegionEntered:
        case TouchPhase::RegionMoved:
        case TouchPhase::RegionExited:
            sample.phase = PointerPhase::Moved;
            break;
        case TouchPhase::Ended:
            sample.phase = PointerPhase::Ended;
            break;
        case TouchPhase::Cancelled:
            sample.phase = PointerPhase::Cancelled;
            break;
    }
    sample.location = location_;
    sample.timestamp = timestamp_;
    sample.kind = type_;
    sample.buttons = buttons_;
    sample.modifiers = modifiers_;
    sample.pressure = force_;
    sample.screenEdge = screenEdge_;
    return sample;
}

std::shared_ptr<View> Touch::rehitTest() const {
    const auto root = root_.lock();
    return root ? root->hitTest(location_) : nullptr;
}

void Touch::clearForReenteringHoverInWindow(const std::shared_ptr<View> &window) {
    root_ = window;
    responder_.reset();
    isDelayed_ = false;
    isFirstTouchForView_ = false;
    isTap_ = false;
    terminalPhaseSent_ = false;
    tapCount_ = 0;
}

void Touch::loadStateFromTouch(const Touch &touch) {
    identifier_ = touch.identifier_;
    timestamp_ = touch.timestamp_;
    phase_ = touch.phase_;
    responder_ = touch.responder_;
    root_ = touch.root_;
    location_ = touch.location_;
    previousLocation_ = touch.previousLocation_;
    isDelayed_ = touch.isDelayed_;
    tapCount_ = touch.tapCount_;
    isFirstTouchForView_ = touch.isFirstTouchForView_;
    isTap_ = touch.isTap_;
    terminalPhaseSent_ = touch.terminalPhaseSent_;
}

void Touch::addGestureRecognizer(const std::shared_ptr<GestureRecognizer> &recognizer) {
    if (!hasGestureRecognizer(*recognizer)) {
        gestureRecognizers_.push_back(recognizer);
    }
}

void Touch::removeGestureRecognizer(const GestureRecognizer &recognizer) {
    std::erase_if(gestureRecognizers_, [&](const auto &weak) {
        const auto strong = weak.lock();
        return !strong || strong.get() == &recognizer;
    });
}

bool Touch::hasGestureRecognizer(const GestureRecognizer &recognizer) const {
    return std::any_of(gestureRecognizers_.begin(), gestureRecognizers_.end(), [&](const auto &weak) {
        return weak.lock().get() == &recognizer;
    });
}

Touches Event::touchesForView(const std::shared_ptr<View> &view) const {
    Touches result;
    for (const auto &touch : touches_) {
        if (touch->view() == view) {
            result.push_back(touch);
        }
    }
    return result;
}

std::shared_ptr<Touch> Event::firstTouchForView(const View &view) const {
    for (const auto &touch : touches_) {
        if (touch->view().get() == &view && touch->isFirstTouchForView()) {
            return touch;
        }
    }
    return nullptr;
}

Touches Event::touchesForWindow(const std::shared_ptr<Window> &window) const {
    Touches result;
    for (const auto &touch : touches_) {
        if (touch->window() == window) {
            result.push_back(touch);
        }
    }
    return result;
}

Event::GestureTouches *Event::gestureTouches(const GestureRecognizer &recognizer) {
    for (auto &entry : gestureTouches_) {
        if (entry.recognizer == &recognizer && !entry.weakRecognizer.expired()) {
            return &entry;
        }
    }
    return nullptr;
}

const Event::GestureTouches *Event::gestureTouches(const GestureRecognizer &recognizer) const {
    for (const auto &entry : gestureTouches_) {
        if (entry.recognizer == &recognizer && !entry.weakRecognizer.expired()) {
            return &entry;
        }
    }
    return nullptr;
}

Event::ResponderTouches *Event::responderTouches(const Responder &responder) {
    for (auto &entry : responderTouches_) {
        if (entry.responder == &responder && !entry.weakResponder.expired()) {
            return &entry;
        }
    }
    return nullptr;
}

const Event::ResponderTouches *Event::responderTouches(const Responder &responder) const {
    for (const auto &entry : responderTouches_) {
        if (entry.responder == &responder && !entry.weakResponder.expired()) {
            return &entry;
        }
    }
    return nullptr;
}

Touches Event::touchesForResponder(const Responder &responder) const {
    const auto *entry = responderTouches(responder);
    return entry ? entry->touches : Touches{};
}

Touches Event::touchesForGestureRecognizer(const GestureRecognizer &recognizer) const {
    const auto *entry = gestureTouches(recognizer);
    return entry ? entry->touches : Touches{};
}

std::shared_ptr<Responder> Event::nextResponder(const Responder *responder) const {
    auto it = std::find_if(route_.begin(), route_.end(), [&](const auto &value) {
        return value.get() == responder;
    });
    if (it != route_.end()) {
        return ++it == route_.end() ? nullptr : *it;
    }
    return responder->nextResponder();
}

std::optional<PointerEvent> Event::pointerEventForView(const View *view, const Touch &touch) const {
    if (!view) {
        return std::nullopt;
    }
    const auto location = touch.locationInView(std::const_pointer_cast<View>(view->shared_from_this()));
    if (!location) {
        return std::nullopt;
    }
    auto sample = touch.pointerEvent();
    sample.location = *location;
    return sample;
}
} // namespace uiui
