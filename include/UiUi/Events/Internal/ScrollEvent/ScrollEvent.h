//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Event.h"
#include "UiUi/Events/InputEvents.h"
#include <functional>

namespace uiui {

// UIScrollPhase as UIScrollEvent reports it.
enum class ScrollPhase { None = 0, MayBegin = 1, Began = 2, Changed = 3, Ended = 4, Cancelled = 5 };

enum class ScrollDeviceCategory {
    Unknown = 0,
    Trackpad = 1,
    LargeTrackpad = 2,
    ContinuousMouse = 3,
    HighResolutionDiscreteMouse = 4,
    LowResolutionDiscreteMouse = 5,
};

namespace detail {

class ScrollEvent : public Event, public std::enable_shared_from_this<ScrollEvent> {
    public:
    using HitTest = std::function<std::vector<std::shared_ptr<GestureRecognizer>>(
        Event &event, const std::shared_ptr<View> &window, ipr::Point location
    )>;

    explicit ScrollEvent(uint64_t identifier);

    uint64_t identifier() const {
        return identifier_;
    }

    void setHitTest(HitTest hitTest) {
        hitTest_ = std::move(hitTest);
    }

    // Runs a delivery made outside the gesture environment's update (the cancelled phase of
    // removeGestureRecognizersSendingCancelledEvent): the owner of the event's gesture environment hands
    // the recognizer's node to its coordinator around `deliver`, as UiUi's nodes are updated only from a
    // coordinator pass. Without a handler `deliver` runs directly.
    using DeliveryHandler =
        std::function<void(GestureRecognizer &recognizer, const std::function<void()> &deliver)>;

    void setDeliveryHandler(DeliveryHandler handler) {
        deliveryHandler_ = std::move(handler);
    }

    // The recognizers kept for the window (the window's entry of _gestureRecognizersByWindow).
    std::vector<std::shared_ptr<GestureRecognizer>> keptGestureRecognizers() const;

    void setHIDEvent(const ScrollFrame &frame, const std::shared_ptr<View> &window, double deliveryTimestamp);

    void clearHIDEvent();

    ScrollPhase phase() const {
        return phase_;
    }

    // A repeated Ended or Cancelled phase is not sent.
    bool shouldSendEvent() const;

    // Discrete only for a mouse whose digitizer surface has no width or height; Continuous
    // otherwise, and without pointer attributes.
    ScrollType scrollType() const;

    // Whether the scroll event reports high-resolution deltas.
    bool isHighResolution() const;

    ScrollDeviceCategory scrollDeviceCategory() const;

    // The location in `view`'s coordinates, or in the window's for null; nullopt when it cannot be
    // converted.
    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view) const;

    ipr::Point acceleratedDelta() const;

    ipr::Point nonAcceleratedDelta() const;

    // The accelerated or non-accelerated delta; for a discrete scroll each nonzero component smaller than
    // DiscreteScrollMinimumDelta (3) becomes ±3; without honoring the scroll direction preference the
    // delta is negated unless the device inverts the direction; then, with Shift held, a discrete scroll of
    // low resolution swaps its axes and negates them.
    ipr::Point adjustedDeltaForPan(bool withAcceleration, bool honoringScrollDirectionPreference) const;

    // Whether the device reports an inverted scroll direction.
    bool directionInvertedFromDevice() const;

    // The recognizers kept for the window, or, in phase MayBegin or Began, those the hit test at the
    // location finds, which are kept.
    std::vector<std::shared_ptr<GestureRecognizer>>
    gestureRecognizersForWindow(const View *window) const override;

    // _componentsChanged:withEvent: with no components. YES.
    bool sendEventToGestureRecognizer(GestureRecognizer &recognizer) override;

    // The phase is the delivered phase.
    void wasDeliveredToGestureRecognizers() override;

    // The delivered phase is Ended or Cancelled.
    bool hasDeliveredTerminalPhase() const;

    // The recognizer leaves the window's kept recognizers.
    void removeGestureRecognizer(const GestureRecognizer &recognizer);

    // Unless the terminal phase was delivered, the kept recognizers receive the event in phase Cancelled
    // (removeGestureRecognizersSendingCancelledEvent); the kept recognizers are dropped.
    void removeGestureRecognizersFromWindows();

    // Each recognizer that received an event since its last reset receives the event with its phase
    // set to Cancelled for the call, then leaves the kept recognizers.
    void removeGestureRecognizersSendingCancelledEvent(
        const std::vector<std::shared_ptr<GestureRecognizer>> &recognizers
    );

    void cleanupAfterDispatch() {}

    private:
    uint64_t identifier_ = 0;
    HitTest hitTest_;
    DeliveryHandler deliveryHandler_;
    ScrollPhase phase_ = ScrollPhase::None;
    ScrollPhase lastReceivedPhase_ = ScrollPhase::None;
    ScrollPhase lastDeliveredPhase_ = ScrollPhase::None;
    // _pointerAttributes: the frame while the event has one.
    std::optional<ScrollFrame> frame_;
    // _sceneReferenceLocation: the frame's location, in the window's coordinates.
    ipr::Point sceneReferenceLocation_;
    std::weak_ptr<View> window_;
    // _gestureRecognizersByWindow: UiUi's event belongs to one window, whose recognizers are kept here
    // once hit-tested (nullopt before).
    mutable std::optional<std::vector<std::weak_ptr<GestureRecognizer>>> gestureRecognizers_;
};

} // namespace detail
} // namespace uiui
