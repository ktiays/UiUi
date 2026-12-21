//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Touch.h"

namespace uiui {
class Responder;
class EventDispatcher;
class GestureRecognizer;

namespace detail {
class GestureEnvironment;
class GestureDelayedEventComponentDispatcher;
class HoverEvent;
class ScrollEvent;
class TransformEvent;
} // namespace detail

// UIEventType, with UIKit's values: the touches event (0), the scroll event (10, UIScrollEvent), the hover
// event and the transform event. Each window has one event of each type (detail::TouchesEvent,
// detail::ScrollEvent, detail::HoverEvent and detail::TransformEvent).
enum class EventType { Touches = 0, Scroll = 10, Hover = 11, Transform = 14 };

// UIEvent. A window's touches event (detail::TouchesEvent, UITouchesEvent) holds every touch that is down,
// Stationary ones included, and the touches that ended or were cancelled in the current digitizer frame;
// its hover event (detail::HoverEvent, UIHoverEvent) holds the hover touch of the pointer over it.
class Event {
    public:
    Event() = default;

    virtual ~Event() = default;

    Event(const Event &) = default;

    Event &operator=(const Event &) = default;

    EventType type() const {
        return type_;
    }

    double timestamp() const {
        return timestamp_;
    }

    // The dispatcher's clock when this event is delivered: the time of the input or display update
    // being processed. A touch a gesture recognizer delayed is delivered later than its timestamp,
    // as UIKit delivers delayed touches from the run loop turn that releases them.
    double deliveryTimestamp() const {
        return deliveryTimestamp_;
    }

    // The pointer buttons held during the event, from the host's frame.
    EventButtonMask buttonMask() const {
        return buttonMask_;
    }

    // The modifier keys held during the event, from the host's frame. UIKit reads the live keyboard state
    // for an event without valid modifiers; a UiUi host always reports them.
    KeyModifierFlags modifierFlags() const {
        return modifierFlags_;
    }

    const Touches &allTouches() const {
        return touches_;
    }

    Touches touchesForView(const std::shared_ptr<View> &view) const;

    Touches touchesForWindow(const std::shared_ptr<Window> &window) const;

    // Every touch of this frame that carries the recognizer, in every phase including Stationary. The
    // hover event answers the recognizer's active touches.
    virtual Touches touchesForGestureRecognizer(const GestureRecognizer &recognizer) const;

    // The touches whose responder is `responder`.
    Touches touchesForResponder(const Responder &responder) const;

    // The view's touch that is its first touch (Touch::isFirstTouchForView), or null.
    std::shared_ptr<Touch> firstTouchForView(const View &view) const;

    // Delivery to a responder retains its responder chain as it was when the call began, across hierarchy
    // changes made by the callbacks (a UiUi rule; UIKit asks -nextResponder live).
    std::shared_ptr<Responder> nextResponder(const Responder *responder) const;

    // The touch's current state in the view's coordinates (its phase as Touch::pointerEvent reports it), or
    // nullopt when the location cannot be converted.
    std::optional<PointerEvent> pointerEventForView(const View *view, const Touch &touch) const;

    protected:
    friend class EventDispatcher;
    friend class detail::GestureEnvironment;
    friend class detail::GestureDelayedEventComponentDispatcher;
    friend class GestureRecognizer;

    // The recognizers the event is delivered to in `window`. None for a plain event.
    virtual std::vector<std::shared_ptr<GestureRecognizer>>
    gestureRecognizersForWindow(const View *window) const {
        return {};
    }

    // Delivers the event's components to the recognizer; returns whether any call was made.
    virtual bool sendEventToGestureRecognizer(GestureRecognizer &recognizer) {
        return false;
    }

    // A recognizer past Changed stops receiving the event.
    virtual void gestureRecognizerNoLongerNeedsSendEvent(GestureRecognizer &recognizer) {}

    // Called by the gesture environment's _updateForEvent:window: once the recognizers had the event.
    virtual void wasDeliveredToGestureRecognizers() {}

    struct GestureTouches {
        const GestureRecognizer *recognizer = nullptr;
        std::weak_ptr<GestureRecognizer> weakRecognizer;
        Touches touches;
    };

    GestureTouches *gestureTouches(const GestureRecognizer &recognizer);

    const GestureTouches *gestureTouches(const GestureRecognizer &recognizer) const;

    struct ResponderTouches {
        const Responder *responder = nullptr;
        std::weak_ptr<Responder> weakResponder;
        Touches touches;
    };

    ResponderTouches *responderTouches(const Responder &responder);

    const ResponderTouches *responderTouches(const Responder &responder) const;

    EventType type_ = EventType::Touches;
    double timestamp_ = 0;
    double deliveryTimestamp_ = 0;
    EventButtonMask buttonMask_ = EventButtonMask::None;
    KeyModifierFlags modifierFlags_ = KeyModifierFlags::None;
    Touches touches_;
    // The per-recognizer and per-responder touch sets (UIKit keys both by object in _keyedTouches).
    std::vector<GestureTouches> gestureTouches_;
    std::vector<ResponderTouches> responderTouches_;
    std::vector<std::shared_ptr<Responder>> route_;
};
} // namespace uiui
