//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Touch.h"
#include <algorithm>
#include <memory>
#include <vector>

namespace uiui::detail {

class TouchesEvent;

// UIGestureDelayedTouch: a touch some gesture recognizers delay, with the number of recognizers that delay
// it, the touch's state when it was first delayed and the event it was delayed in. The dispatcher shares
// one per touch among the recognizers that delay it.
struct GestureDelayedTouch {
    // Number of recognizers currently delaying the touch.
    long delayCount = 0;
    // Set on the copy made by sendDelayedTouches to deliver the touch's current phase after its saved one.
    bool clonedForSecondDelivery = false;
    // The live touch.
    std::shared_ptr<Touch> touch;
    // The touch's state snapshot captured when first delayed.
    std::shared_ptr<Touch> stateWhenDelayed;
    // The touch's state snapshot when delivered.
    std::shared_ptr<Touch> stateWhenDelivered;
    // Clone of the event the touch was delayed in.
    std::shared_ptr<TouchesEvent> event;

    // The touch and event are shared, the saved state is copied, the stateWhenDelivered is not.
    std::shared_ptr<GestureDelayedTouch> copy() const;

    void saveCurrentTouchState();

    // The delivered state's phase for a copy, the saved state's otherwise.
    TouchPhase phaseForDelivery() const;

    double timestampForDelivery() const;
};

// UIGestureDelayedEventComponentDispatcher: the delayed touches of the recognizers that delay touches, and
// the queue of those to send to their views. Departure: UIKit has one per application; UiUi has one per
// gesture environment, so per window, as its touches events are.
class GestureDelayedEventComponentDispatcher {
    public:
    GestureDelayedEventComponentDispatcher() = default;

    GestureDelayedEventComponentDispatcher(const GestureDelayedEventComponentDispatcher &) = delete;

    GestureDelayedEventComponentDispatcher &
    operator=(const GestureDelayedEventComponentDispatcher &) = delete;

    // -delayedTouchForTouch:event:: finds or creates the touch's delayed touch (saving the touch's state
    // and cloning the event at creation), counts one more delaying recognizer and marks the touch delayed.
    std::shared_ptr<GestureDelayedTouch>
    delayedTouchForTouch(const std::shared_ptr<Touch> &touch, const TouchesEvent &event);

    // -enqueueDelayedTouchToSend:: counts one delaying recognizer less; at zero the delayed touch leaves
    // the delayed touches and, when its touch is still delayed and it is not queued yet, is queued to
    // send.
    void enqueueDelayedTouchToSend(const std::shared_ptr<GestureDelayedTouch> &delayedTouch);

    // -removeDelayedTouch:: counts one delaying recognizer less; at zero the touch is no longer delayed
    // and the delayed touch is dropped without being sent.
    void removeDelayedTouch(const std::shared_ptr<GestureDelayedTouch> &delayedTouch);

    // -removeDelayedTouchesToSend:: the touches are no longer delayed and leave the queue.
    void removeDelayedTouchesToSend(const std::vector<std::shared_ptr<GestureDelayedTouch>> &delayedTouches);

    // -sendDelayedTouches, run by the node coordinator's didUpdate handler: each queued touch is delivered
    // to its responder in its saved phase and, when the touch changed since, in its current phase too (a
    // Stationary touch then reads Moved); a touch cancelled before its saved began was sent is dropped.
    // The queue is sorted by delivery timestamp and delivered in runs of one phase, one call per responder
    // and run, with the delayed touch's cloned event.
    void sendDelayedTouches();

    // -cancelDelayedTouches:touches:fromEvent:: the delayed touches take their saved state, the touches
    // with a responder among `touches` and the delayed ones are cancelled for their views, and only the
    // phases are restored afterwards.
    void cancelDelayedTouches(
        const std::vector<std::shared_ptr<GestureDelayedTouch>> &delayedTouches,
        const Touches &touches,
        TouchesEvent &event
    );

    // -touchesBeganWasDelayedForTouch:: the touch has a delayed touch, delayed or queued, is still
    // delayed, and was delayed in its Began phase.
    bool touchesBeganWasDelayedForTouch(const Touch &touch) const;

    // -removeTouch:: the touch's queued delayed touches leave the queue.
    void removeTouch(const Touch &touch);

    // The time of the input or display update being processed, which a delayed touch's event reports as
    // its delivery timestamp (Event::deliveryTimestamp, a UiUi value).
    void setCurrentTime(double time) {
        currentTime_ = std::max(currentTime_, time);
    }

    bool hasDelayedTouches() const {
        return !delayedTouches_.empty() || !delayedTouchesToSend_.empty();
    }

    private:
    static std::shared_ptr<GestureDelayedTouch>
    delayedTouchForUITouch(const Touch &touch, const std::vector<std::shared_ptr<GestureDelayedTouch>> &list);

    std::vector<std::shared_ptr<GestureDelayedTouch>> delayedTouches_;
    std::vector<std::shared_ptr<GestureDelayedTouch>> delayedTouchesToSend_;
    double currentTime_ = 0;
};

} // namespace uiui::detail
