//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/Internal/GestureEnvironment.h"
#include "UiUi/Events/Responder.h"
#include <algorithm>
#include <limits>
#include <unordered_set>

namespace uiui::detail {
namespace {
bool terminal(GestureState state) {
    return state == GestureState::Ended || state == GestureState::Failed || state == GestureState::Cancelled;
}

uint64_t nextEventIdentifier() {
    static uint64_t counter = 0;
    return ++counter;
}

// The responder chain of `responder` when a delivery begins (Event::nextResponder).
std::vector<std::shared_ptr<Responder>> responderChain(const std::shared_ptr<Responder> &responder) {
    std::vector<std::shared_ptr<Responder>> route;
    std::unordered_set<const Responder *> visited;
    for (auto current = responder; current && visited.insert(current.get()).second;
         current = current->nextResponder()) {
        route.push_back(current);
    }
    return route;
}
} // namespace

GestureEnvironment::GestureEnvironment(uint64_t touchesEventIdentifier)
    : touchesEvent_(
          std::make_shared<TouchesEvent>(
              touchesEventIdentifier ? touchesEventIdentifier : nextEventIdentifier()
          )
      ),
      scrollEvent_(std::make_shared<ScrollEvent>(nextEventIdentifier())),
      transformEvent_(std::make_shared<TransformEvent>(nextEventIdentifier())),
      hoverEvent_(std::make_shared<HoverEvent>(nextEventIdentifier())),
      delayedEventComponentDispatcher_(std::make_shared<GestureDelayedEventComponentDispatcher>()),
      handle_(std::make_shared<GestureEnvironment *>(this)) {
    touchesEvent_->setGestureRecognizerFilter(
        [this](const auto &recognizer, const auto &touch, bool forContinuation) {
            return shouldReceiveTouch(recognizer, touch, forContinuation);
        }
    );
    touchesEvent_->setGestureDelayedEventComponentDispatcher(delayedEventComponentDispatcher_.get());
    touchesEvent_->setGestureEnvironment(this);
    hoverEvent_->setGestureRecognizerFilter([this](const auto &recognizer, const auto &touch) {
        return shouldReceiveHoverTouch(recognizer, touch);
    });
    scrollEvent_->setHitTest([this](Event &event, const std::shared_ptr<View> &window, ipr::Point location) {
        return nonComponentEventHitTestGestureRecognizers(event, window, location, Channel::Scroll);
    });
    transformEvent_->setHitTest(
        [this](Event &event, const std::shared_ptr<View> &window, ipr::Point location) {
            return nonComponentEventHitTestGestureRecognizers(event, window, location, Channel::Transform);
        }
    );
    const auto deliver = [this](GestureRecognizer &recognizer, const std::function<void()> &delivery) {
        deliverOutsideUpdate(recognizer, delivery);
    };
    scrollEvent_->setDeliveryHandler(deliver);
    transformEvent_->setDeliveryHandler(deliver);
}

// The deliveries still scheduled are dropped with the environment; the recognizers they retained may be
// destroyed by it, so they stop referring to the environment first.
GestureEnvironment::~GestureEnvironment() {
    handle_.reset();
    const auto deliveries = std::exchange(touchContinuationDeliveryActions_, {});
    for (const auto &[recognizer, delivery] : deliveries) {
        if (recognizer->gestureEnvironment_ == this) {
            recognizer->gestureEnvironment_ = nullptr;
        }
    }
    for (const auto &entry : participants_) {
        if (const auto recognizer = entry.recognizer.lock();
            recognizer && recognizer->gestureEnvironment_ == this) {
            recognizer->gestureEnvironment_ = nullptr;
        }
    }
    participants_.clear();
    touchesEvent_->setGestureRecognizerFilter({});
    touchesEvent_->setGestureDelayedEventComponentDispatcher(nullptr);
    touchesEvent_->setGestureEnvironment(nullptr);
    hoverEvent_->setGestureRecognizerFilter({});
    scrollEvent_->setHitTest({});
    scrollEvent_->setDeliveryHandler({});
    transformEvent_->setHitTest({});
    transformEvent_->setDeliveryHandler({});
    coordinator_.reset();
}

GestureNodeCoordinator &GestureEnvironment::nodeCoordinator() {
    if (!coordinator_) {
        // The willUpdate handler runs touch continuation actions; the didUpdate handler dispatches delayed
        // touches. Allocated apart from its control block so weak references from nodes do not retain its
        // storage after destruction.
        coordinator_ = std::shared_ptr<GestureNodeCoordinator>(new GestureNodeCoordinator(
            [handle = std::weak_ptr<GestureEnvironment *>(handle_)] {
                if (const auto environment = handle.lock()) {
                    (*environment)->runTouchContinuationActions();
                }
            },
            [dispatcher =
                 std::weak_ptr<GestureDelayedEventComponentDispatcher>(delayedEventComponentDispatcher_)] {
                if (const auto strong = dispatcher.lock()) {
                    strong->sendDelayedTouches();
                }
            }
        ));
        coordinator_->setUpdateRequestHandler(updateRequested_);
    }
    return *coordinator_;
}

void GestureEnvironment::setUpdateRequestHandler(std::function<void()> handler) {
    updateRequested_ = std::move(handler);
    if (coordinator_) {
        coordinator_->setUpdateRequestHandler(updateRequested_);
    }
}

GestureEnvironment::Participant *GestureEnvironment::participant(const GestureRecognizer &recognizer) {
    for (auto &entry : participants_) {
        if (entry.address == &recognizer) {
            return &entry;
        }
    }
    return nullptr;
}

const GestureEnvironment::Participant *
GestureEnvironment::participant(const GestureRecognizer &recognizer) const {
    for (const auto &entry : participants_) {
        if (entry.address == &recognizer) {
            return &entry;
        }
    }
    return nullptr;
}

GestureEnvironment::Participant &
GestureEnvironment::addParticipant(const std::shared_ptr<GestureRecognizer> &recognizer, Channel channel) {
    if (auto *existing = participant(*recognizer)) {
        return *existing;
    }
    Participant entry;
    if (const auto previous = recognizer->gestureEnvironment_; previous && previous != this) {
        // The recognizer's view moved here from another window: it keeps the touches it received there
        // until its node fails with coordinatorChanged on joining this environment's coordinator.
        if (const auto *old = previous->participant(*recognizer); old && old->channel == Channel::Pointer) {
            for (const auto &[identifier, weak] : recognizer->activeTouches_) {
                if (!weak.expired()) {
                    entry.previousEnvironmentPointers.insert(identifier);
                }
            }
        }
        previous->forgetGestureRecognizer(*recognizer);
    }
    if (recognizer->delayedEventComponentDispatcher() != delayedEventComponentDispatcher_) {
        recognizer->enqueueDelayedTouchesToSend();
        recognizer->delayedEventComponentDispatcher_ = delayedEventComponentDispatcher_;
    }
    entry.recognizer = recognizer;
    entry.address = recognizer.get();
    entry.channel = channel;
    participants_.push_back(std::move(entry));
    recognizer->gestureEnvironment_ = this;
    nodeCoordinator();
    recognizer->node_->setStoredCoordinator(coordinator_);
    return participants_.back();
}

void GestureEnvironment::addGestureRecognizer(const std::shared_ptr<GestureRecognizer> &recognizer) {
    addParticipant(recognizer, Channel::Pointer);
}

bool GestureEnvironment::shouldReceiveTouch(
    const std::shared_ptr<GestureRecognizer> &recognizer,
    const std::shared_ptr<Touch> &touch,
    bool forContinuation
) {
    const auto view = recognizer->view();
    if (!recognizer->isEnabled() || !view) {
        return false;
    }
    if (forContinuation && (terminal(recognizer->state()) || !recognizer->supportsTouchContinuation())) {
        return false;
    }
    if (!participant(*recognizer) && !recognizer->node_->coordinator()) {
        // A recognizer that was reset left its events; acceptance must not inspect contact state
        // retained from its previous sequence.
        recognizer->activeTouches_.clear();
    }
    const auto sample = touch->pointerEvent();
    const auto receiver = recognizer->delegate();
    const auto &kinds = recognizer->allowedPointerKinds();
    const auto *existing = participant(*recognizer);
    const bool matchingKind = !recognizer->requiresExclusivePointerKind() || !existing ||
                              !existing->pointerKind || *existing->pointerKind == sample.kind;
    if (!matchingKind ||
        (!kinds.empty() && std::find(kinds.begin(), kinds.end(), sample.kind) == kinds.end())) {
        return false;
    }
    // After the touch type, enabled and state checks and before _shouldReceiveEvent: and the delegate, a
    // recognizer of a window with an exclusive-touch view receives touches only when that view descends
    // from its view.
    if (const auto &exclusive = touchesEvent_->exclusiveTouchView();
        exclusive && !exclusive->isDescendantOfView(view)) {
        return false;
    }
    const bool accepts = recognizer->shouldReceiveEvent(*touchesEvent_) &&
                         (!receiver || receiver->shouldReceiveEvent(*recognizer, *touchesEvent_)) &&
                         recognizer->shouldReceiveTouch(*touch, *touchesEvent_) &&
                         recognizer->acceptsPointer(sample) &&
                         (!recognizer->shouldReceive_ || recognizer->shouldReceive_(sample)) &&
                         (!receiver || receiver->shouldReceiveTouch(*recognizer, *touch));
    if (!accepts || recognizer->view() != view || !recognizer->isEnabled()) {
        return false;
    }
    auto &entry = addParticipant(recognizer, Channel::Pointer);
    if (entry.channel == Channel::Hover || terminal(recognizer->state())) {
        return false;
    }
    if (!entry.pointerKind) {
        entry.pointerKind = sample.kind;
    }
    return true;
}

bool GestureEnvironment::shouldReceiveHoverTouch(
    const std::shared_ptr<GestureRecognizer> &recognizer, const std::shared_ptr<Touch> &touch
) {
    const auto view = recognizer->view();
    if (!recognizer->isEnabled() || !view || terminal(recognizer->state())) {
        return false;
    }
    if (!participant(*recognizer) && !recognizer->node_->coordinator()) {
        recognizer->activeTouches_.clear();
    }
    const auto *existing = participant(*recognizer);
    const auto &kinds = recognizer->allowedPointerKinds();
    const bool matchingKind = !recognizer->requiresExclusivePointerKind() || !existing ||
                              !existing->pointerKind || *existing->pointerKind == touch->type();
    if (!matchingKind ||
        (!kinds.empty() && std::find(kinds.begin(), kinds.end(), touch->type()) == kinds.end())) {
        return false;
    }
    const auto receiver = recognizer->delegate();
    const auto &event = *hoverEvent_;
    const bool accepts = recognizer->shouldReceiveEvent(event) &&
                         (!receiver || receiver->shouldReceiveEvent(*recognizer, event)) &&
                         recognizer->shouldReceiveTouch(*touch, event) &&
                         (!receiver || receiver->shouldReceiveTouch(*recognizer, *touch));
    if (!accepts || recognizer->view() != view || !recognizer->isEnabled()) {
        return false;
    }
    auto &entry = addParticipant(recognizer, Channel::Hover);
    if (entry.channel != Channel::Hover) {
        return false;
    }
    if (!entry.pointerKind) {
        entry.pointerKind = touch->type();
    }
    return true;
}

std::vector<std::shared_ptr<GestureRecognizer>>
GestureEnvironment::nonComponentEventHitTestGestureRecognizers(
    Event &event, const std::shared_ptr<View> &window, ipr::Point location, Channel channel
) {
    std::vector<std::shared_ptr<GestureRecognizer>> recognizers;
    if (!window) {
        return recognizers;
    }
    for (auto container = window->hitTest(location); container; container = container->superview()) {
        for (const auto &recognizer : container->gestureRecognizers()) {
            if (!recognizer->isEnabled() || recognizer->view() != container ||
                terminal(recognizer->state())) {
                continue;
            }
            if (!participant(*recognizer) && !recognizer->node_->coordinator()) {
                // A recognizer that was reset left its events; acceptance must not inspect contact state
                // retained from its previous sequence.
                recognizer->activeTouches_.clear();
            }
            const auto receiver = recognizer->delegate();
            if (!recognizer->shouldReceiveEvent(event) ||
                (receiver && !receiver->shouldReceiveEvent(*recognizer, event))) {
                continue;
            }
            if (recognizer->view() != container || !recognizer->isEnabled()) {
                continue;
            }
            addParticipant(recognizer, channel);
            recognizers.push_back(recognizer);
        }
        if (container == window) {
            break;
        }
    }
    return recognizers;
}

void GestureEnvironment::deliverOutsideUpdate(
    GestureRecognizer &recognizer, const std::function<void()> &deliver
) {
    const auto node = recognizer.node_;
    nodeCoordinator().enqueueUpdates({node}, [&](GestureNode &updated) {
        if (&updated != node.get()) {
            return;
        }
        deliver();
        updated.ensureUpdated();
    });
}

void GestureEnvironment::updateForEvent(Event &event, const View *window) {
    const auto touchesLifetime = touchesEvent_;
    const auto hoverLifetime = hoverEvent_;
    const bool touches = event.type() == EventType::Touches;
    delayedEventComponentDispatcher_->setCurrentTime(event.deliveryTimestamp());
    runTouchContinuationActions();
    const auto recognizers = event.gestureRecognizersForWindow(window);
    std::vector<std::shared_ptr<GestureNode>> nodes;
    nodes.reserve(recognizers.size());
    for (const auto &recognizer : recognizers) {
        nodes.push_back(recognizer->node_);
    }
    nodeCoordinator().enqueueUpdates(nodes, [&](GestureNode &node) {
        const auto it = std::find_if(recognizers.begin(), recognizers.end(), [&](const auto &recognizer) {
            return recognizer->node_.get() == &node;
        });
        if (it == recognizers.end()) {
            return;
        }
        auto &recognizer = **it;
        if (terminal(recognizer.state())) {
            event.gestureRecognizerNoLongerNeedsSendEvent(recognizer);
            return;
        }
        if (event.sendEventToGestureRecognizer(recognizer)) {
            recognizer.delivered_ = true;
            node.ensureUpdated();
        }
    });
    // Delay active events to responders for any recognizer that received delivery since its last
    // reset while still Possible, or whose gesture node is blocked.
    for (const auto &recognizer : recognizers) {
        if ((recognizer->delivered_ && recognizer->state() == GestureState::Possible) ||
            recognizer->node_->isBlocked()) {
            recognizer->delayActiveEventsToRespondersIfNeeded();
        }
    }
    event.wasDeliveredToGestureRecognizers();
    // A touch that ended or was cancelled in this frame leaves the next frame's event; the recognizers
    // that did not receive its end no longer count it among their active touches.
    if (!touches) {
        return;
    }
    for (const auto &recognizer : recognizers) {
        std::erase_if(recognizer->activeTouches_, [](const auto &entry) {
            const auto touch = entry.second.lock();
            return !touch || touch->phase() == TouchPhase::Ended || touch->phase() == TouchPhase::Cancelled;
        });
    }
}

void GestureEnvironment::scheduleTouchContinuationDeliveryForGestureRecognizer(
    const std::shared_ptr<GestureRecognizer> &recognizer, TouchContinuationDelivery delivery
) {
    if (!recognizer || !delivery) {
        return;
    }
    for (auto &[scheduled, existing] : touchContinuationDeliveryActions_) {
        if (scheduled == recognizer) {
            existing = std::move(delivery);
            return;
        }
    }
    touchContinuationDeliveryActions_.emplace_back(recognizer, std::move(delivery));
}

void GestureEnvironment::runTouchContinuationActions() {
    if (touchContinuationDeliveryActions_.empty()) {
        return;
    }
    const auto lifetime = touchesEvent_;
    const auto deliveries = touchContinuationDeliveryActions_;
    std::vector<std::shared_ptr<GestureNode>> nodes;
    nodes.reserve(deliveries.size());
    for (const auto &[recognizer, delivery] : deliveries) {
        nodes.push_back(recognizer->node_);
    }
    nodeCoordinator().enqueueUpdatesForNodes(nodes, [&](GestureNode &node) {
        const auto recognizer = GestureRecognizer::gestureRecognizerForNode(node);
        if (!recognizer) {
            return;
        }
        for (const auto &[scheduled, delivery] : deliveries) {
            if (scheduled == recognizer) {
                delivery(*recognizer);
                break;
            }
        }
    });
    // -removeAllObjects after the blocks ran: a delivery scheduled while they ran is dropped as well.
    touchContinuationDeliveryActions_.clear();
}

void GestureEnvironment::performTouchContinuation(const std::shared_ptr<View> &overrideHitTestedView) {
    const auto event = touchesEvent_;
    const auto touches = event->allTouches();
    // Remove touches from recognizers that do not opt into keeping them across continuation.
    for (const auto &touch : touches) {
        for (const auto &recognizer : touch->gestureRecognizers()) {
            if (!recognizer->keepTouchesOnContinuation()) {
                recognizer->removeTouch(touch, *event, true);
            }
        }
    }

    // Remember each touch's phase before marking it cancelled.
    struct Remembered {
        std::shared_ptr<Touch> touch;
        TouchPhase phase;
    };

    std::vector<Remembered> remembered;
    for (const auto &touch : touches) {
        if (touch->view() && touch->phase() != TouchPhase::Cancelled) {
            remembered.push_back({touch, touch->phase()});
            touch->phase_ = TouchPhase::Cancelled;
        }
    }
    // Flush pending gesture node updates before cancelling responders.
    nodeCoordinator().enqueueUpdates({}, {});
    // Deliver touchesCancelled to each affected responder (delayed touches are excluded by
    // touchesForResponder).
    for (const auto &responder : event->respondersForWindow(nullptr)) {
        if (const auto cancelled = event->touchesForResponder(*responder, TouchPhase::Cancelled);
            !cancelled.empty()) {
            event->route_ = responderChain(responder);
            responder->touchesCancelled(cancelled, *event);
        }
    }
    event->route_.clear();
    // Restore each touch's remembered phase and clear terminal-phase tracking for active touches.
    for (const auto &[touch, phase] : remembered) {
        touch->phase_ = phase;
    }
    for (const auto &touch : touches) {
        if (touch->phase() == TouchPhase::Began || touch->phase() == TouchPhase::Moved ||
            touch->phase() == TouchPhase::Stationary) {
            touch->terminalPhaseSent_ = false;
        }
    }
    // Re-hit-test each touch (or route to the override view) and attach it to the new target.
    for (const auto &touch : touches) {
        const auto target = overrideHitTestedView ? overrideHitTestedView : touch->rehitTest();
        if (!target) {
            continue;
        }
        // The target's window stops being an exclusive-touch window.
        event->setHasExclusiveTouchWindow(false);
        event->setExclusiveTouchView(nullptr);
        touch->setResponder(target);
        event->addGestureRecognizersForTouchContinuationFromContainer(target, touch);
        for (const auto &recognizer : touch->gestureRecognizers()) {
            recognizer->addTouch(touch, *event);
        }
    }
}

void GestureEnvironment::advanceTime(double timestamp) {
    delayedEventComponentDispatcher_->setCurrentTime(timestamp);
    if (!coordinator_) {
        return;
    }
    const auto nodes = coordinator_->attachedNodes();
    for (const auto &node : nodes) {
        if (const auto recognizer = GestureRecognizer::gestureRecognizerForNode(*node);
            recognizer && node->coordinator() == coordinator_.get() && !terminal(recognizer->state())) {
            recognizer->advanceTime(timestamp);
        }
    }
    coordinator_->processUpdates();
}

bool GestureEnvironment::hasGesturesAdvancingWithTime() const {
    if (!coordinator_) {
        return false;
    }
    for (const auto &node : coordinator_->attachedNodes()) {
        if (const auto recognizer = GestureRecognizer::gestureRecognizerForNode(*node);
            recognizer && node->coordinator() == coordinator_.get() && !terminal(recognizer->state()) &&
            recognizer->advancesWithTime()) {
            return true;
        }
    }
    return false;
}

void GestureEnvironment::finishUpdate() {
    std::erase_if(participants_, [](const auto &entry) { return entry.recognizer.expired(); });
}

void GestureEnvironment::removeGestureRecognizerFromEvents(GestureRecognizer &recognizer) {
    touchesEvent_->removeGestureRecognizer(recognizer);
    hoverEvent_->removeGestureRecognizer(recognizer);
    scrollEvent_->removeGestureRecognizer(recognizer);
    transformEvent_->removeGestureRecognizer(recognizer);
    std::erase_if(participants_, [&](const auto &entry) { return entry.address == &recognizer; });
    if (recognizer.gestureEnvironment_ == this) {
        recognizer.gestureEnvironment_ = nullptr;
    }
}

// The touches the recognizer still receives here, and those it kept from the environment it left, are
// cancelled for it in one touchesCancelled call, on copies: the touches themselves stay down.
void GestureEnvironment::removeGestureRecognizerSendingCancelledEvent(GestureRecognizer &recognizer) {
    const auto *entry = participant(recognizer);
    if (!entry) {
        return;
    }
    if (entry->channel == Channel::Hover) {
        const auto lifetime = hoverEvent_;
        hoverEvent_->removeGestureRecognizersSendingCancelledEvent({recognizer.shared_from_this()});
    }
    if (recognizer.activeScrollEvent_.lock() == scrollEvent_) {
        const auto lifetime = scrollEvent_;
        scrollEvent_->removeGestureRecognizersSendingCancelledEvent({recognizer.shared_from_this()});
    }
    if (entry->channel == Channel::Pointer) {
        Touches touches;
        for (const auto &touch : touchesEvent_->touchesForGestureRecognizer(recognizer)) {
            if (touch->phase() != TouchPhase::Ended && touch->phase() != TouchPhase::Cancelled) {
                touches.push_back(touch);
            }
        }
        for (const auto identifier : entry->previousEnvironmentPointers) {
            const auto active = recognizer.activeTouches_.find(identifier);
            if (auto touch = active != recognizer.activeTouches_.end() ? active->second.lock() : nullptr;
                touch && std::find(touches.begin(), touches.end(), touch) == touches.end()) {
                touches.push_back(std::move(touch));
            }
        }
        if (!touches.empty()) {
            Event event;
            for (const auto &touch : touches) {
                auto cancelled = std::make_shared<Touch>(*touch);
                cancelled->phase_ = TouchPhase::Cancelled;
                event.timestamp_ = std::max(event.timestamp_, cancelled->timestamp());
                event.touches_.push_back(std::move(cancelled));
            }
            event.deliveryTimestamp_ = event.timestamp_;
            event.gestureTouches_.push_back({&recognizer, recognizer.weak_from_this(), event.touches_});
            const auto cancelled = event.touches_;
            recognizer.touchesCancelled(cancelled, event);
        }
    }
    removeGestureRecognizerFromEvents(recognizer);
}

// The touch channel's touches that remain in the recognizer's active touches came from the environment of
// a window its view left; its node stops tracking them as ignoreTouch:forEvent: would.
void GestureEnvironment::ignoreActiveEvents(GestureRecognizer &recognizer) {
    if (auto *entry = participant(recognizer)) {
        if (entry->channel == Channel::Pointer) {
            std::set<GestureEventIdentifier> touches;
            for (const auto &[identifier, weak] : recognizer.activeTouches_) {
                touches.insert(GestureEventIdentifier::touch(identifier));
            }
            recognizer.node_->stopTrackingEvents(touches);
        }
    }
    if (recognizer.activeScrollEvent_.lock() == scrollEvent_) {
        scrollEvent_->removeGestureRecognizer(recognizer);
    }
    if (recognizer.activeTransformEvent_.lock() == transformEvent_) {
        transformEvent_->removeGestureRecognizer(recognizer);
    }
}

void GestureEnvironment::forgetGestureRecognizer(GestureRecognizer &recognizer) {
    removeGestureRecognizerFromEvents(recognizer);
}

void GestureEnvironment::cancelAllGestureRecognizersAndRemoveAllHoverTouches() {
    const auto lifetime = hoverEvent_;
    hoverEvent_->cancelAllGestureRecognizersAndRemoveAllHoverTouches();
}

void GestureEnvironment::removeGestureRecognizersFromWindows() {
    const auto scrollLifetime = scrollEvent_;
    const auto transformLifetime = transformEvent_;
    scrollEvent_->removeGestureRecognizersFromWindows();
    transformEvent_->sendCancelledPhaseAndRemoveGestureRecognizers();
}

} // namespace uiui::detail
