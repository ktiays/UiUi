//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Event.h"
#include <functional>

namespace uiui::detail {

class GestureDelayedEventComponentDispatcher;
class GestureEnvironment;

// UITouchesEvent: one per window dispatcher, rebuilt by every digitizer frame. It holds every touch that
// is down, Stationary ones included, plus the touches that ended or were cancelled in the frame, and the
// touch set of each gesture recognizer and of each responder.  Departure: UIKit's touches event spans the
// windows of its scene; UiUi has one per window.
class TouchesEvent : public Event, public std::enable_shared_from_this<TouchesEvent> {
    public:
    // Offers a began touch's container chain to the recognizers that may receive it: answers whether the
    // recognizer accepts the touch. The owner of the event's gesture environment provides it.
    // `forContinuation` adds the continuation condition (the recognizer's class supports touch
    // continuation).
    using GestureRecognizerFilter = std::function<bool(
        const std::shared_ptr<GestureRecognizer> &, const std::shared_ptr<Touch> &, bool forContinuation
    )>;

    explicit TouchesEvent(uint64_t identifier) : identifier_(identifier) {}

    // The identifier gesture nodes track for this event; stable across frames.
    uint64_t identifier() const {
        return identifier_;
    }

    void setGestureRecognizerFilter(GestureRecognizerFilter filter) {
        filter_ = std::move(filter);
    }

    // The application's _gestureDelayedEventComponentDispatcher as this event sees it (UiUi has one per
    // gesture environment, the owner of this event).
    void setGestureDelayedEventComponentDispatcher(GestureDelayedEventComponentDispatcher *dispatcher) {
        delayedEventComponentDispatcher_ = dispatcher;
    }

    // The gesture environment that owns this event and schedules its recognizers' touch continuation
    // deliveries (UIKit: the application's _gestureEnvironment).
    void setGestureEnvironment(GestureEnvironment *environment) {
        gestureEnvironment_ = environment;
    }

    GestureEnvironment *gestureEnvironment() const {
        return gestureEnvironment_;
    }

    void setTimestamps(double timestamp, double deliveryTimestamp) {
        timestamp_ = timestamp;
        deliveryTimestamp_ = deliveryTimestamp;
    }

    // Empties the event, its per-recognizer and per-responder sets and its per-window caches before a
    // frame adds its touches.
    void clearTouches();

    // The touch joins the event and the set of its responder. A touch that is not Began, or one added for
    // delayed delivery, joins the set of every recognizer it carries; a Began touch with a responder
    // collects its recognizers from its responder up. The global edge swipe branch and the cancellation of
    // recognizers left delaying the touch's previous sequence are not built: UiUi starts a new Touch for
    // every sequence, so no touch carries a previous sequence's delay.
    void addTouch(const std::shared_ptr<Touch> &touch, bool forDelayedDelivery = false);

    Touches touchesForResponder(const Responder &responder, TouchPhase phase) const;

    using Event::touchesForResponder;

    // The responders of the window's touches.
    std::vector<std::shared_ptr<Responder>> respondersForWindow(const View *window) const;

    // The recognizer's touches in `phase`.
    Touches touchesForGesture(const GestureRecognizer &recognizer, TouchPhase phase) const;

    // The union of the recognizers of the window's touches, in the order their touches carry them.
    std::vector<std::shared_ptr<GestureRecognizer>>
    gestureRecognizersForWindow(const View *window) const override;

    // For a recognizer in Possible, Began or Changed (read once), its Began, Moved, Ended and Cancelled
    // touches, each set in one call and in that order. Stationary touches are never passed. Returns
    // whether any call was made.
    bool sendEventToGestureRecognizer(GestureRecognizer &recognizer) override;

    // Every Began touch of the recognizer's set leaves the set and drops the recognizer.
    void gestureRecognizerNoLongerNeedsSendEvent(GestureRecognizer &recognizer) override;

    // _removeGestureRecognizer:fromComponents: with the recognizer's touches.
    void removeGestureRecognizer(const GestureRecognizer &recognizer);

    // Each touch drops the recognizer and leaves the recognizer's set.
    void removeGestureRecognizerFromComponents(const GestureRecognizer &recognizer, const Touches &touches);

    // The touch loses its responder and leaves the responder's set.
    void clearViewForTouch(const std::shared_ptr<Touch> &touch);

    // The touch loses its responder and its recognizers and leaves the event. UIKit also clears the
    // touch's window; UiUi keeps the touch's root, which its coordinate conversions use.
    void removeTouch(const std::shared_ptr<Touch> &touch);

    // The responders of the touches that are not Began and whose touchesBegan: was not delayed receive
    // touchesCancelled, the phases are restored, and every recognizer of each touch drops its delay of the
    // touch (_touchWasCancelled:) before the delayed-touch dispatcher forgets the touch (removeTouch:).
    void cancelComponents(const Touches &touches);

    // AddGestureRecognizersFromContainer for continuation.
    void addGestureRecognizersForTouchContinuationFromContainer(
        const std::shared_ptr<View> &container, const std::shared_ptr<Touch> &touch
    ) {
        addGestureRecognizersFromContainer(container, touch, true);
    }

    // The touch leaves the recognizer's set.
    void removeTouchFromGestureRecognizer(const Touch &touch, const GestureRecognizer &recognizer);

    std::shared_ptr<TouchesEvent> cloneEvent() const;

    const std::shared_ptr<View> &exclusiveTouchView() const {
        return exclusiveTouchView_;
    }

    void setExclusiveTouchView(std::shared_ptr<View> view) {
        exclusiveTouchView_ = std::move(view);
    }

    // The windows that have an exclusive-touch view. UiUi's event has one window, so the set holds that
    // window or nothing.
    bool hasExclusiveTouchWindow() const {
        return hasExclusiveTouchWindow_;
    }

    void setHasExclusiveTouchWindow(bool value) {
        hasExclusiveTouchWindow_ = value;
    }

    // Some recognizer collected from the view's container chain
    // (_collectGestureRecognizersFromContainer:withBlock:) is enabled and in Possible, Began or Changed.
    // (Its block also drops the window's cached recognizer set for a recognizer that is not; UiUi caches
    // none.).
    bool anyInterestedGestureRecognizersForTouchInView(const std::shared_ptr<View> &view) const;

    private:
    void addGestureRecognizersFromContainer(
        const std::shared_ptr<View> &container, const std::shared_ptr<Touch> &touch, bool forContinuation
    );

    void collectGestureRecognizersFromContainer(
        const std::shared_ptr<View> &container,
        const std::function<bool(const std::shared_ptr<GestureRecognizer> &)> &body
    ) const;

    void addTouchToGestureRecognizer(
        const std::shared_ptr<Touch> &touch, const std::shared_ptr<GestureRecognizer> &recognizer
    );

    uint64_t identifier_ = 0;
    std::shared_ptr<View> exclusiveTouchView_;
    bool hasExclusiveTouchWindow_ = false;
    GestureRecognizerFilter filter_;
    GestureDelayedEventComponentDispatcher *delayedEventComponentDispatcher_ = nullptr;
    GestureEnvironment *gestureEnvironment_ = nullptr;
};

} // namespace uiui::detail
