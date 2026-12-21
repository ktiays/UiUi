//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Event.h"
#include <functional>

namespace uiui::detail {

class HoverEvent;

class HoverTouchDeliveryTable {
    public:
    // The touch and three empty sets.
    explicit HoverTouchDeliveryTable(std::shared_ptr<Touch> touch);

    const std::shared_ptr<Touch> &touch() const {
        return touch_;
    }

    // The union of the three sets.
    std::vector<std::shared_ptr<GestureRecognizer>> gestureRecognizers() const;

    // An exiting recognizer leaves its set and is delivered RegionExited; an updating one is delivered
    // RegionMoved; a beginning one moves to the updating set and is delivered RegionEntered; any other is
    // not delivered.
    TouchPhase updateGestureRecognizerForDelivery(const GestureRecognizer &recognizer);

    // The recognizer leaves the three sets.
    void removeGestureRecognizer(const GestureRecognizer &recognizer);

    // The sets are emptied and their recognizers are cancelled.
    void cancelAllGestureRecognizers();

    void updateForEvent(HoverEvent &event, bool forcingHitTest);

    private:
    std::shared_ptr<Touch> touch_;
    std::vector<std::weak_ptr<GestureRecognizer>> beginningGestureRecognizers_;
    std::vector<std::weak_ptr<GestureRecognizer>> updatingGestureRecognizers_;
    std::vector<std::weak_ptr<GestureRecognizer>> exitingGestureRecognizers_;
};

// Hover event (`UIHoverEvent`). UiUi maintains one per window gesture environment for the window's
// pointer hover touch, updated by the dispatcher (`EventDispatcher::updateHoverTouchWithFrame`) and
// delivered to the window.
class HoverEvent : public Event, public std::enable_shared_from_this<HoverEvent> {
    public:
    using GestureRecognizerFilter =
        std::function<bool(const std::shared_ptr<GestureRecognizer> &, const std::shared_ptr<Touch> &)>;

    explicit HoverEvent(uint64_t identifier);

    uint64_t identifier() const {
        return identifier_;
    }

    void setGestureRecognizerFilter(GestureRecognizerFilter filter) {
        filter_ = std::move(filter);
    }

    void setTimestamps(double timestamp, double deliveryTimestamp) {
        timestamp_ = timestamp;
        deliveryTimestamp_ = deliveryTimestamp;
    }

    void setButtonMask(EventButtonMask buttonMask) {
        buttonMask_ = buttonMask;
    }

    void setModifierFlags(KeyModifierFlags modifierFlags) {
        modifierFlags_ = modifierFlags;
    }

    // The window's hover touch, or null.
    std::shared_ptr<Touch> hoverTouch() const {
        return hoverTouch_;
    }

    // The touch joins the event.
    void setHoverTouch(std::shared_ptr<Touch> touch);

    // The touch leaves the event and its delivery table is dropped. UIKit also clears the touch's window;
    // UiUi keeps its root, which its coordinate conversions use.
    void removeHoverTouch();

    void addHasOutstandingUpdateTouch(const std::shared_ptr<Touch> &touch);

    bool hasOutstandingUpdates() const {
        return !touchesWithOutstandingUpdates_.empty();
    }

    // The outstanding updates are cleared.
    void didSendEvent() {
        touchesWithOutstandingUpdates_.clear();
    }

    // SetNeedsUpdateForWindow without forcing hit testing.
    void setNeedsUpdateForWindow(const View *window) {
        setNeedsUpdateForWindow(window, false);
    }

    void setNeedsHitTestResetForWindow(const View *window) {
        setNeedsUpdateForWindow(window, true);
    }

    // The delivery table of each of the window's hover touches (made when needed) updates for the event.
    void setNeedsUpdateForWindow(const View *window, bool forcingHitTest);

    bool isPointerLocked() const {
        return pointerLocked_;
    }

    // A change cancels every recognizer of every delivery table (_cancelAllGestureRecognizers).
    void setPointerLocked(bool locked);

    void cancelAllGestureRecognizers();

    // Every recognizer is cancelled and the window's hover touch leaves the event.
    void cancelAllGestureRecognizersAndRemoveAllHoverTouches();

    // The recognizer's active touches.
    Touches touchesForGestureRecognizer(const GestureRecognizer &recognizer) const override;

    // The union of the recognizers of the delivery tables of the window's hover touches.
    std::vector<std::shared_ptr<GestureRecognizer>>
    gestureRecognizersForWindow(const View *window) const override;

    // Each delivery table decides the recognizer's delivery (updateGestureRecognizerForDelivery), and the
    // touches go in at most three calls, in this order: the RegionEntered touches to
    // _componentsBegan:withEvent:, the RegionMoved touches to _componentsChanged:withEvent: only when a
    // touch with an outstanding update is among the recognizer's active touches (or it has none and some
    // touch has an outstanding update), and the RegionExited touches to _componentsEnded:withEvent:.
    // Always answers YES.
    bool sendEventToGestureRecognizer(GestureRecognizer &recognizer) override;

    // Each of the recognizer's touches leaves it (removeTouch:fromGestureRecognizer:).
    void gestureRecognizerNoLongerNeedsSendEvent(GestureRecognizer &recognizer) override;

    // Each of the recognizer's touches leaves it.
    void removeGestureRecognizer(const GestureRecognizer &recognizer);

    // Each recognizer receives _componentsCancelled:withEvent: with its touches and then leaves them.
    void removeGestureRecognizersSendingCancelledEvent(
        const std::vector<std::shared_ptr<GestureRecognizer>> &recognizers
    );

    // The touch's delivery table drops the recognizer.
    void removeTouchFromGestureRecognizer(const Touch &touch, const GestureRecognizer &recognizer);

    private:
    friend class HoverTouchDeliveryTable;

    HoverTouchDeliveryTable &deliveryTableByTouchCreateIfNeeded(const std::shared_ptr<Touch> &touch);

    bool shouldReceiveTouch(
        const std::shared_ptr<GestureRecognizer> &recognizer, const std::shared_ptr<Touch> &touch
    ) {
        return filter_ && filter_(recognizer, touch);
    }

    uint64_t identifier_ = 0;
    GestureRecognizerFilter filter_;
    std::shared_ptr<Touch> hoverTouch_;
    // _deliveryTableByTouch: the table of the hover touch, while it is in the event.
    std::unique_ptr<HoverTouchDeliveryTable> deliveryTable_;
    std::vector<std::shared_ptr<Touch>> touchesWithOutstandingUpdates_;
    bool pointerLocked_ = false;
};

} // namespace uiui::detail
