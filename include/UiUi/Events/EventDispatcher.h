//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Gestures/Internal/GestureEnvironment.h"
#include <deque>
#include <map>

namespace uiui {

namespace detail {
class PointerArbiter;
}

// One dispatcher per root (a window, or a detached root view that plays a window's part). It keeps the
// touch of every contact (UIKit's touch map) and the root's touches event, and plays the parts of
// UIApplication and UIWindow in touch delivery. Touches reference their views weakly; delivery retains
// responders.
class EventDispatcher : public std::enable_shared_from_this<EventDispatcher> {
    public:
    EventDispatcher(const EventDispatcher &) = delete;

    EventDispatcher &operator=(const EventDispatcher &) = delete;

    static std::shared_ptr<EventDispatcher> create(std::shared_ptr<View> root);

    std::shared_ptr<View> rootView() const {
        return root_.lock();
    }

    // Host touch input: one digitizer frame, in root coordinates. The frame's touches are updated
    // (updateTouchesWithDigitizerEventAndDetermineIfShouldSend), the touches event is sent to the gesture
    // recognizers and then to the views unless every touch is Stationary (sendEvent), and Began and Moved
    // touches become Stationary afterwards (finishDigitizerEventDispatch).
    void dispatchTouches(TouchesFrame frame);

    // Cancels every input of the window (cancelAllInputsOnEventRoutingScene).
    void cancelAllPointers();

    // Cancels the touch of one contact as cancelAllPointers cancels touches. Its contact is ignored until it
    // lifts.
    void cancelPointer(uint64_t identifier);

    std::shared_ptr<View> exclusiveTouchView() const;

    // Advances the gesture recognizers' timers and processes their updates (which sends released delayed
    // touches), then the root's animations.
    void update(double timestamp = 0);

    // Host scroll input, in root coordinates: the window's scroll event (detail::ScrollEvent,
    // UIScrollEvent) takes the frame and is sent to the gesture recognizers it hit-tested when its
    // sequence began. Views receive no scroll input; a scroll view scrolls through its pan gesture
    // recognizer, as in UIKit.
    void dispatchScroll(ScrollFrame frame);

    // Host transform input, in root coordinates: the window's transform event (detail::TransformEvent,
    // UITransformEvent) accumulates the frame and is sent to its gesture recognizers.
    void dispatchTransform(TransformFrame frame);

    // The window's scroll and transform events.
    std::shared_ptr<detail::ScrollEvent> scrollEvent() const {
        return gestures_->scrollEvent();
    }

    std::shared_ptr<detail::TransformEvent> transformEvent() const {
        return gestures_->transformEvent();
    }

    // Host hover input, in root coordinates: the window's hover touch follows the pointer
    // (updateHoverTouch) and the window's hover event is sent. An exited frame ends the hover touch, which
    // leaves the event after the delivery. Views receive no hover input; hover reaches gesture recognizers
    // only, as in UIKit.
    void dispatchHover(HoverFrame frame);

    // A change of the scene's pointer lock cancels every hover recognizer; while the pointer is locked,
    // only recognizers that want hover events then receive them.
    void setPointerLocked(bool locked);

    // The window's hover event (detail::HoverEvent, UIHoverEvent).
    std::shared_ptr<detail::HoverEvent> hoverEvent() const {
        return gestures_->hoverEvent();
    }

    // The window's pointer arbiter, made on first use. UIKit has one per process; UiUi has one per window.
    // The dispatcher tells it where the pointer is after each hover frame and each frame of a pressed
    // pointer.
    const std::shared_ptr<detail::PointerArbiter> &pointerArbiter();

    // The scene's drawsPointer changed: the arbiter shows or hides its drawn pointer.
    void updateDrawnPointer();

    bool dispatchKey(KeyEvent event);

    bool hasPendingGestures() const {
        return gestures_->hasPendingGestures();
    }

    // Whether an attached recognizer advances with time and needs the host's display updates meanwhile.
    bool hasGesturesAdvancingWithTime() const {
        return gestures_->hasGesturesAdvancingWithTime();
    }

    // Schedules `timer` to fire timeInterval seconds after the dispatcher's current time (see Timer) and
    // requests the host's next display update through the root layer's redraw request. Throws
    // std::invalid_argument for a null or invalidated timer and std::logic_error for a scheduled one.
    void addTimer(const std::shared_ptr<Timer> &timer);

    // Whether a timer is scheduled; the scene keeps its host's display updates coming meanwhile.
    bool hasPendingTimers() const {
        return !timers_.empty();
    }

    // The dispatcher of the window (or detached root) `view` is in, or null.
    static std::shared_ptr<EventDispatcher> eventDispatcherForView(const View &view);

    // The touches event of this dispatcher's window.
    std::shared_ptr<detail::TouchesEvent> touchesEvent() const {
        return gestures_->touchesEvent();
    }

    void performTouchContinuation(const std::shared_ptr<View> &overrideHitTestedView);

    // Runs the gesture environment's scheduled touch continuation deliveries and processes the
    // coordinator's updates: the coordinator pass a recognizer's update outside an event causes in UIKit,
    // whose willUpdate handler runs the deliveries (detail::GestureEnvironment::runTouchContinuationActions).
    // For an input source UiUi emulates without a recognizer (see ItemButton::presentMenu).
    void runTouchContinuationActions();

    // The contacts that have a touch.
    size_t activePointerCount() const {
        return touches_.size();
    }

    // The time of the input or display update being processed, or of the last one processed.
    double currentTime() const {
        return clock_;
    }

    double lastTouchTimestamp() const {
        return lastTouchTimestamp_;
    }

    // One responder or recognizer of -[UIApplication
    // _cancelTouchesOrPresses:withEvent:includingGestures:notificationBlock:] and the touches cancelled
    // for it (UIKit's map table entry).
    struct CancelledTouches {
        std::shared_ptr<Responder> responder;
        std::shared_ptr<GestureRecognizer> recognizer;
        Touches touches;
    };

    // Every touch becomes Cancelled and is listed under its responder and, when `includingGestures`, under
    // each of its recognizers; `notificationBlock` runs with the lists; then each recognizer ignores its
    // touches, and a touch that still has recognizers loses its responder (_clearViewForTouch:) while one
    // without recognizers leaves the event (_removeTouch:). The press branches are not built (UiUi has no
    // presses).
    static void cancelTouchesOrPresses(
        const Touches &touches,
        detail::TouchesEvent &event,
        bool includingGestures,
        const std::function<void(const std::vector<CancelledTouches> &)> &notificationBlock
    );

    // CancelTouchesOrPresses without gestures; each responder with a touch among `sendingCancelToViewsOf`
    // receives one touchesCancelled with all its cancelled touches.
    static void cancelViewProcessingOfTouchesOrPresses(
        const Touches &touches, detail::TouchesEvent &event, const Touches &sendingCancelToViewsOf
    );

    void clearTouchesOfView(const View &view);

    private:
    friend class Window;
    static std::shared_ptr<EventDispatcher> createForWindow(std::shared_ptr<Window> window);

    explicit EventDispatcher(std::shared_ptr<View> root);

    public:
    // Unschedules the pending timers; those that fire on teardown run their blocks
    // (Timer::setFiresOnTeardown).
    ~EventDispatcher();

    private:
    std::unique_ptr<detail::GestureEnvironment>
    makeGestureEnvironment(uint64_t touchesEventIdentifier = 0) const;

    enum class CommandKind { Touches, CancelAll, Cancel, Update, Scroll, Transform, Hover, PointerLock };

    struct Command {
        CommandKind kind;
        double timestamp = 0;
        uint64_t identifier = 0;
        TouchesFrame frame;
        ScrollFrame scroll;
        TransformFrame transform;
        HoverFrame hover;
    };

    void enqueue(Command command);

    // __updateTouchesWithDigitizerEventAndDetermineIfShouldSend, inlined in
    // __dispatchPreprocessedEventFromEventQueue: the touches event is cleared; a contact without a touch
    // starts one (hit test, responder); an existing touch takes the contact's location and pressure and
    // becomes Moved from Began or Stationary only when they changed; a touch whose contact is missing
    // ends; every touch is added to the event. Returns whether any touch is not Stationary.
    bool updateTouchesWithDigitizerEventAndDetermineIfShouldSend(const TouchesFrame &frame);

    // __finishDigitizerEventDispatch, inlined in the post-dispatch block: every Began or Moved touch
    // becomes Stationary. A touch that ended or was cancelled leaves the touch map. An exclusive-touch
    // window without a remaining touch that has a view or recognizers loses its exclusive-touch view and
    // leaves the event's exclusive-touch windows.
    void finishDigitizerEventDispatch();

    void startNewTouch(const TouchContact &contact, double timestamp);

    // __setTouchViewNilWithGestureCheck: when the touch's view applies exclusive touch and another touch
    // of the window has a view the touch's view does not descend from, the touch only loses its view;
    // otherwise, when some recognizer from its view up is interested, it first joins the event and
    // collects those recognizers (_addTouch:forDelayedDelivery:NO), then loses its view.
    void setTouchViewNilWithGestureCheck(const std::shared_ptr<Touch> &touch);

    // Whether a touch counts toward the window's touches. In a window whose safe area is inset, only
    // touches inside the safe area count.
    bool touchCountsForWindow(const Touch &touch) const;

    // __startNewUITouch's tap counting: the window's tap series older than 1.1 s after their last lift are
    // dropped; a series whose last lift was at most 0.35 s ago, that is still a tap and started less than
    // 45 points away on each axis takes the touch, otherwise a new series starts at the touch. The series
    // counts one more tap, which becomes the touch's tap count.
    void countTapForNewTouch(const std::shared_ptr<Touch> &touch, double timestamp);

    // _UpdateTouchTapCount: the series of the touch stops being a tap, and is dropped, when the touch has
    // been down longer than 0.75 s or, with `checkLocation`, is 45 points or more from where the series
    // started on either axis. An Ended touch records its lift time and leaves its series; an Ended touch
    // that is no longer a tap has its tap count reset to 0.
    void updateTouchTapCount(Touch &touch, bool checkLocation, double timestamp);

    // Updates the window's hover touch from an incoming hover frame: an exited frame makes the hover touch
    // RegionExited; otherwise an existing hover touch becomes RegionMoved and takes the frame's location,
    // and without one a new hover touch begins RegionEntered at the location as an IndirectPointer touch
    // on the hover event. While the pointer is pressed (its IndirectPointer touch is down), its hover
    // touch follows that press and is not updated independently.
    void updateHoverTouch(const HoverFrame &frame);

    // UIKit's press of a pointer continues its hover touch: __startNewUITouch makes the hover touch the
    // pressed touch, so the hover touch's phase is the press's phase until it hovers again. UiUi keeps the
    // press and the hover touch as two touches; the hover touch takes the phase of the window's
    // IndirectPointer touch after each digitizer frame.
    void updateHoverTouchForPointerTouches();

    // UiUi design: the arbiter's drawn pointer follows the window's pointer contact in a digitizer frame.
    void updatePointerArbiterForPointerTouches(const TouchesFrame &frame);

    void sendEvent();

    // Each responder of the window receives touchesBegan, touchesMoved, touchesEnded and touchesCancelled,
    // each with its touches in that phase and only when non-empty; the touches it receives touchesEnded
    // for have their terminal phase sent. The responder-based event deliverer is not built.
    void sendTouchesForEvent();

    void cancelTouches(const Touches &touches);

    // Runs the blocks of the timers whose fire date `timestamp` reached, in fire-date order (scheduling
    // order for equal dates). A timer scheduled by a block fires at a later input or update.
    void fireTimers(double timestamp);

    friend class Timer;

    // Unschedules `timer` (Timer::invalidate).
    void removeTimer(const Timer &timer);

    void processScroll(const ScrollFrame &frame);

    void processTransform(const TransformFrame &frame);

    void cancelAllInputsOnEventRoutingScene();

    // Updates the hover touch, sends the hover event to the window when it has a hover touch, marks it
    // sent, and removes an exited touch afterwards.
    void processHover(const HoverFrame &frame);

    std::vector<std::shared_ptr<View>> routeAt(ipr::Point location);

    uint32_t nextPathIndex() const;

    std::weak_ptr<View> root_;
    std::shared_ptr<View> retainedRoot_;
    std::unique_ptr<detail::GestureEnvironment> gestures_;
    std::shared_ptr<detail::PointerArbiter> pointerArbiter_;
    // The touch map: the touch of each contact, until the frame after its end.
    std::map<uint64_t, std::shared_ptr<Touch>> touches_;

    // The window's tap series (UITouchData).
    struct TouchData {
        ipr::Point startTouchDownLocation;
        unsigned lastTapCount = 0;
        double lastTouchUpTimestamp = 0;
        double lastTouchDownTimestamp = 0;
        bool touchIsValidTap = true;
        std::weak_ptr<Touch> lastTouch;
    };

    std::vector<std::shared_ptr<TouchData>> touchData_;
    std::deque<Command> commands_;
    // The scheduled timers, retained until they fire (non-repeating) or are invalidated.
    std::vector<std::shared_ptr<Timer>> timers_;
    uint64_t nextTimerSequence_ = 0;
    // The time of the input or display update being processed, never decreasing; the time a
    // delivery happens, which is later than a delayed touch's own timestamp.
    double clock_ = 0;
    double lastTouchTimestamp_ = 0;
    bool dispatching_ = false;
};

} // namespace uiui
