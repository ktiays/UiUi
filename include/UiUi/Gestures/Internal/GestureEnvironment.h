//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Internal/HoverEvent/HoverEvent.h"
#include "UiUi/Events/Internal/ScrollEvent/ScrollEvent.h"
#include "UiUi/Events/Internal/TouchesEvent/TouchesEvent.h"
#include "UiUi/Events/Internal/TransformEvent/TransformEvent.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Gestures/Internal/GestureDelayedEventComponentDispatcher/GestureDelayedEventComponentDispatcher.h"
#include "UiUi/Gestures/Internal/GestureNodeCoordinator/GestureNodeCoordinator.h"
#include "UiUi/Views/View/View.h"
#include <set>

namespace uiui::detail {

class GestureEnvironment {
    public:
    // `touchesEventIdentifier` keeps the identifier of a previous environment's touches event (0 makes a new
    // one): the identifier stays stable for the window's lifetime.
    explicit GestureEnvironment(uint64_t touchesEventIdentifier = 0);

    GestureEnvironment(const GestureEnvironment &) = delete;

    GestureEnvironment &operator=(const GestureEnvironment &) = delete;

    ~GestureEnvironment();

    // Created on first use. Its willUpdate handler runs the touch continuation actions; its didUpdate
    // handler sends the delayed touches. The coordinator calls both only from a processUpdates that has
    // work.
    GestureNodeCoordinator &nodeCoordinator();

    // The recognizer joins this environment, which then schedules its touch continuation deliveries and
    // owns its node's coordinator.
    void addGestureRecognizer(const std::shared_ptr<GestureRecognizer> &recognizer);

    // A touch continuation delivery: the block a recognizer method schedules, run with the recognizer.
    using TouchContinuationDelivery = std::function<void(GestureRecognizer &)>;

    // Stores the delivery in touchContinuationDeliveryActions, a strong-to-strong table keyed by
    // recognizer. One delivery per recognizer: a later schedule replaces the earlier one. The table
    // retains the recognizer until its delivery runs.
    void scheduleTouchContinuationDeliveryForGestureRecognizer(
        const std::shared_ptr<GestureRecognizer> &recognizer, TouchContinuationDelivery delivery
    );

    void runTouchContinuationActions();

    void performTouchContinuation(const std::shared_ptr<View> &overrideHitTestedView);

    // The delayed-touch dispatcher of this environment's touches event (see
    // GestureDelayedEventComponentDispatcher for the departure from UIKit's per-application one).
    GestureDelayedEventComponentDispatcher &delayedEventComponentDispatcher() {
        return *delayedEventComponentDispatcher_;
    }

    // The owner's request for its host's next display update, made when the coordinator has work left
    // outside processing (see GestureNodeCoordinator::setUpdateRequestHandler).
    void setUpdateRequestHandler(std::function<void()> handler);

    // The window's touches event, which the dispatcher rebuilds each frame. Departure: UIKit's application
    // owns the touches event of each window; here the environment owns it, so the two are replaced
    // together when a failed dispatch resets the environment. Its began touches collect their recognizers
    // through this environment's filter.
    const std::shared_ptr<TouchesEvent> &touchesEvent() const {
        return touchesEvent_;
    }

    void updateForEvent(Event &event, const View *window);

    // The window's hover event (UIKit: the application's UIHoverEvent). Its hover touch's recognizers are
    // collected through this environment's filter (shouldReceiveHoverTouch).
    const std::shared_ptr<HoverEvent> &hoverEvent() const {
        return hoverEvent_;
    }

    // The window's scroll event.
    const std::shared_ptr<ScrollEvent> &scrollEvent() const {
        return scrollEvent_;
    }

    // The window's transform event (UIKit: the application's UITransformEvent).
    const std::shared_ptr<TransformEvent> &transformEvent() const {
        return transformEvent_;
    }

    void cancelAllGestureRecognizersAndRemoveAllHoverTouches();

    void removeGestureRecognizersFromWindows();

    // Advances the attached recognizers' timers, then processes the coordinator's updates, as UIKit's
    // run-loop driver does before the run loop sleeps.
    void advanceTime(double timestamp);

    // Drops the bookkeeping of destroyed recognizers.
    void finishUpdate();

    bool hasPendingGestures() const {
        return coordinator_ && coordinator_->hasAttachedNodes();
    }

    // Whether an attached, unfinished recognizer advances with time (GestureRecognizer::advancesWithTime).
    bool hasGesturesAdvancingWithTime() const;

    void removeGestureRecognizerFromEvents(GestureRecognizer &recognizer);

    // The recognizer receives touchesCancelled for the touches it still receives, then leaves them; a
    // hover recognizer receives _hoverCancelled:withEvent: from the hover event; a recognizer receiving
    // the scroll event receives it in the cancelled phase; a recognizer receiving the transform event
    // leaves it.
    void removeGestureRecognizerSendingCancelledEvent(GestureRecognizer &recognizer);

    void ignoreActiveEvents(GestureRecognizer &recognizer);

    // Called when a recognizer is destroyed.
    void forgetGestureRecognizer(GestureRecognizer &recognizer);

    private:
    // The event a recognizer joined this environment through. A recognizer of the scroll or transform event
    // may receive touches as well; the scroll and transform events keep their own recipients.
    enum class Channel { Pointer, Scroll, Transform, Hover };

    // A recognizer carried by this environment's events.
    struct Participant {
        std::weak_ptr<GestureRecognizer> recognizer;
        GestureRecognizer *address = nullptr;
        Channel channel = Channel::Pointer;
        // The touches it still received from the environment it left when its view moved to this window
        // (UIKit: its _activeEvents). Cancelled when its node fails with coordinatorChanged.
        std::set<uint64_t> previousEnvironmentPointers;
        std::optional<PointerKind> pointerKind;
    };

    Participant *participant(const GestureRecognizer &recognizer);

    const Participant *participant(const GestureRecognizer &recognizer) const;

    bool shouldReceiveTouch(
        const std::shared_ptr<GestureRecognizer> &recognizer,
        const std::shared_ptr<Touch> &touch,
        bool forContinuation
    );

    bool shouldReceiveHoverTouch(
        const std::shared_ptr<GestureRecognizer> &recognizer, const std::shared_ptr<Touch> &touch
    );

    Participant &addParticipant(const std::shared_ptr<GestureRecognizer> &recognizer, Channel channel);

    std::vector<std::shared_ptr<GestureRecognizer>> nonComponentEventHitTestGestureRecognizers(
        Event &event, const std::shared_ptr<View> &window, ipr::Point location, Channel channel
    );

    // Runs a delivery made outside updateForEvent (a cancelled phase) with the recognizer's node handed to
    // the coordinator, and brings the node up to date afterwards.
    void deliverOutsideUpdate(GestureRecognizer &recognizer, const std::function<void()> &deliver);

    // This environment's events, each with its identifier. UIKit has one touches event per event-routing
    // scene shared by the scene's windows; UiUi has one per window, which only differs for globally scoped
    // pairs across windows (see the class comment).
    std::shared_ptr<TouchesEvent> touchesEvent_;
    std::shared_ptr<ScrollEvent> scrollEvent_;
    std::shared_ptr<TransformEvent> transformEvent_;
    std::shared_ptr<HoverEvent> hoverEvent_;
    std::shared_ptr<GestureDelayedEventComponentDispatcher> delayedEventComponentDispatcher_;
    std::shared_ptr<GestureNodeCoordinator> coordinator_;
    // Reset first by the destructor: the coordinator's willUpdate handler reaches the environment through
    // it, and the coordinator may outlive the environment during a processing pass.
    std::shared_ptr<GestureEnvironment *> handle_;
    std::function<void()> updateRequested_;
    std::vector<Participant> participants_;
    std::vector<std::pair<std::shared_ptr<GestureRecognizer>, TouchContinuationDelivery>>
        touchContinuationDeliveryActions_;
};

} // namespace uiui::detail
