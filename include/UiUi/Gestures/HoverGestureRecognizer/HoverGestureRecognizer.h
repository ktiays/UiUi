//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Gestures/GestureRecognizer.h"

namespace uiui {

// UIHoverGestureRecognizer: recognizes a pointer over its view. It receives only the hover event
// (detail::HoverEvent), whose delivery table decides when the pointer enters, moves over and leaves the
// view: it begins when the pointer enters, changes while it moves, and ends when it leaves (a cancelled
// delivery cancels it). It holds the one hover touch it began with.
class HoverGestureRecognizer : public GestureRecognizer {
    public:
    HoverGestureRecognizer() = default;

    // The current touch's location, or the zero point without one. A null view means root (window)
    // coordinates.
    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view = nullptr) const override;

    // YES from the initializer.
    bool pausesWhilePanning() const {
        return pausesWhilePanning_;
    }

    void setPausesWhilePanning(bool pauses) {
        pausesWhilePanning_ = pauses;
    }

    long trackpadFingerDownCount() const {
        return trackpadFingerDownCount_;
    }

    long previousTrackpadFingerDownCount() const {
        return previousTrackpadFingerDownCount_;
    }

    // Receives hover events only.
    bool shouldReceiveEvent(const Event &event) const override {
        return event.type() == EventType::Hover;
    }

    // Any touch while it has none, then only its own.
    bool shouldReceiveTouch(const Touch &touch, const Event &event) const override;

    bool conformsToHoverEventRespondable() const override {
        return true;
    }

    bool isPaused() const override;

    bool canPrevent(const std::shared_ptr<GestureRecognizer> &other) const override {
        return false;
    }

    bool canBePreventedBy(const std::shared_ptr<GestureRecognizer> &other) const override {
        return false;
    }

    bool canCancel(const std::shared_ptr<GestureRecognizer> &other) const override {
        return false;
    }

    bool canBeCancelledBy(const std::shared_ptr<GestureRecognizer> &other) const override {
        return false;
    }

    protected:
    // Without a current hover event and with exactly one touch, the recognizer keeps the event and the
    // touch, takes the event's trackpad finger count and begins.
    void hoverEntered(const Touches &touches, const Event &event) override;

    // For its own event and touch, the finger count becomes the previous one, the event's count is taken,
    // and the recognizer changes.
    void hoverMoved(const Touches &touches, const Event &event) override;

    // For its own event, its internal state is reset and it ends.
    void hoverExited(const Touches &touches, const Event &event) override;

    // For its own event, its internal state is reset and it is cancelled.
    void hoverCancelled(const Touches &touches, const Event &event) override;

    // The event and the touch are released and both finger counts become 0.
    void reset() override;

    private:
    // The event and the touch are released; the finger count becomes the previous one and 0.
    void resetInternalState();

    // _currentHoverEvent and _currentTouch (strong in UIKit).
    std::shared_ptr<const Event> currentHoverEvent_;
    std::shared_ptr<Touch> currentTouch_;
    bool pausesWhilePanning_ = true;
    long previousTrackpadFingerDownCount_ = 0;
    long trackpadFingerDownCount_ = 0;
};
} // namespace uiui
