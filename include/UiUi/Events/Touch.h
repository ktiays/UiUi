//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/PointerEvent.h"
#include <memory>
#include <optional>
#include <vector>

namespace uiui {
class View;
class Window;
class EventDispatcher;
class GestureRecognizer;

namespace detail {
class GestureEnvironment;
class TouchesEvent;
class HoverEvent;
class HoverTouchDeliveryTable;
class GestureDelayedEventComponentDispatcher;
} // namespace detail

// UITouchPhase in UIKit's order (Began 0, Moved 1, Stationary 2, Ended 3, Cancelled 4, RegionEntered 5,
// RegionMoved 6, RegionExited 7). A touch that is down and did not change in a frame is Stationary: it
// stays in the frame's event but is never passed to a touches method. The region phases belong to a hover
// touch: the pointer entered the window, moved over it, or left it.
enum class TouchPhase {
    Began,
    Moved,
    Stationary,
    Ended,
    Cancelled,
    RegionEntered,
    RegionMoved,
    RegionExited
};

using TouchType = PointerKind;

// One mutable object per contact (UITouch), updated by every digitizer frame while the contact is down.
// Copy values when recording input history.
class Touch {
    public:
    uint64_t identifier() const {
        return identifier_;
    }

    TouchPhase phase() const {
        return phase_;
    }

    TouchType type() const {
        return type_;
    }

    double timestamp() const {
        return timestamp_;
    }

    double force() const {
        return force_;
    }

    // The number of taps in a row this touch ends, counted when it begins: a touch that begins within 0.35
    // s of the previous tap's lift and less than 45 points from where that series started, on each axis,
    // continues it. A touch that moves 45 points or more from there, or stays down longer than 0.75 s,
    // ends the series, and when it ends its tap count becomes 0.
    unsigned tapCount() const {
        return tapCount_;
    }

    // The digitizer path of the contact, stable while it is down.
    uint32_t pathIndex() const {
        return pathIndex_;
    }

    // The view of the touch's responder, the hit-tested view. It is null once the touch's view processing
    // was cancelled or the view left the window while recognizers kept the touch.
    std::shared_ptr<View> view() const {
        return responder_.lock();
    }

    bool isFirstTouchForView() const {
        return isFirstTouchForView_;
    }

    // The touch comes from a pointer (a mouse or a trackpad). UIKit sets it on the hover touch it makes
    // for a pointer event, which is the touch the pointer's press continues. UiUi sets it on hover touches
    // and on the touches of IndirectPointer contacts.
    bool isPointerTouch() const {
        return isPointerTouch_;
    }

    // A gesture recognizer delays the touch, so views do not receive it until the delay is released.
    bool isDelayed() const {
        return isDelayed_;
    }

    std::shared_ptr<Window> window() const;

    std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view) const;

    // The location in the previous digitizer frame (the current one when the touch began).
    std::optional<ipr::Point> previousLocationInView(const std::shared_ptr<View> &view) const;

    // The recognizers this touch is delivered to, collected when it began.
    std::vector<std::shared_ptr<GestureRecognizer>> gestureRecognizers() const;

    // The touch's current state as one contact's sample, in root coordinates. A Stationary touch reports
    // Moved: touches methods never receive it.
    PointerEvent pointerEvent() const;

    private:
    friend class EventDispatcher;
    friend class detail::GestureEnvironment;
    friend class detail::TouchesEvent;
    friend class detail::HoverEvent;
    friend class detail::HoverTouchDeliveryTable;

    friend class detail::GestureDelayedEventComponentDispatcher;
    friend class GestureRecognizer;

    std::shared_ptr<View> rehitTest() const;

    // Takes the other touch's identifier, timestamp, phase, tap count, responder, window, current and
    // previous location and flags (isDelayed, firstTouchForView, isTap and the terminal-phase flag among
    // them). Pressure, type and recognizers are not loaded.
    void loadStateFromTouch(const Touch &touch);

    // A hover touch that was a pressed touch re-attaches to the window and drops its responder, tap
    // count, and transient flags while retaining its pointer touch identity before hovering again.
    void clearForReenteringHoverInWindow(const std::shared_ptr<View> &window);

    void setResponder(const std::shared_ptr<View> &responder) {
        responder_ = responder;
    }

    void addGestureRecognizer(const std::shared_ptr<GestureRecognizer> &recognizer);

    void removeGestureRecognizer(const GestureRecognizer &recognizer);

    bool hasGestureRecognizer(const GestureRecognizer &recognizer) const;

    uint64_t identifier_ = 0;
    TouchPhase phase_ = TouchPhase::Began;
    TouchType type_ = TouchType::Touch;
    double timestamp_ = 0;
    double force_ = 0;
    uint32_t buttons_ = 0;
    uint32_t modifiers_ = 0;
    ScreenEdgeInput screenEdge_;
    uint32_t pathIndex_ = 0;
    ipr::Point location_;
    ipr::Point previousLocation_;
    // _responder: the hit-tested view. UIKit retains it; UiUi keeps it weak, so a destroyed view receives
    // nothing.
    std::weak_ptr<View> responder_;
    std::weak_ptr<View> root_;
    bool isDelayed_ = false;
    bool isPointerTouch_ = false;
    bool isFirstTouchForView_ = false;
    // Tap count and whether the touch still qualifies as a tap.
    unsigned tapCount_ = 0;
    bool isTap_ = false;
    bool terminalPhaseSent_ = false;
    std::vector<std::weak_ptr<GestureRecognizer>> gestureRecognizers_;
};

using Touches = std::vector<std::shared_ptr<Touch>>;
} // namespace uiui
