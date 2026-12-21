//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Events/EventDispatcher.h"
#include "Source/Interactions/PointerInteraction/Internal/PointerArbiter/PointerArbiter.h"
#include "UiUi/Application/Window.h"
#include <algorithm>
#include <limits>
#include <unordered_set>
#include <set>
#include <stdexcept>
#include <cmath>
#include <utility>

namespace uiui {

namespace {
bool isTerminal(PointerPhase phase) {
    return phase == PointerPhase::Ended || phase == PointerPhase::Cancelled;
}

bool isTerminal(TouchPhase phase) {
    return phase == TouchPhase::Ended || phase == TouchPhase::Cancelled;
}

// The hover touch's identifier: a key outside the hosts' contact identifiers, so its node tracking never
// meets a touch's.
constexpr uint64_t kHoverTouchIdentifier = std::numeric_limits<uint64_t>::max() - 3;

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

EventDispatcher::EventDispatcher(std::shared_ptr<View> root)
    : root_(std::move(root)), gestures_(makeGestureEnvironment()) {}

EventDispatcher::~EventDispatcher() {
    auto timers = std::move(timers_);
    timers_.clear();
    std::sort(timers.begin(), timers.end(), [](const auto &a, const auto &b) {
        return a->fireDate_ != b->fireDate_ ? a->fireDate_ < b->fireDate_ : a->sequence_ < b->sequence_;
    });
    for (const auto &timer : timers) {
        timer->scheduled_ = false;
        timer->dispatcher_.reset();
        if (!timer->firesOnTeardown_ || timer->repeats_ || !timer->valid_) {
            continue;
        }
        const auto block = std::move(timer->block_);
        timer->valid_ = false;
        if (block) {
            block(*timer);
        }
    }
}

// The gesture coordinator's update requests go to the hosts through the root layer's redraw request, the
// path View::setNeedsLayout uses: a host whose display link is paused resumes it and its next tick's
// update processes the gesture updates (GestureNodeCoordinator::setUpdateRequestHandler).
std::unique_ptr<detail::GestureEnvironment>
EventDispatcher::makeGestureEnvironment(uint64_t touchesEventIdentifier) const {
    auto environment = std::make_unique<detail::GestureEnvironment>(touchesEventIdentifier);
    environment->setUpdateRequestHandler([root = root_] {
        if (const auto view = root.lock()) {
            view->layer()->setNeedsRedraw();
        }
    });
    return environment;
}

std::shared_ptr<EventDispatcher> EventDispatcher::create(std::shared_ptr<View> root) {
    if (!root || root->superview()) {
        throw std::invalid_argument("The dispatcher requires a detached root view");
    }
    auto dispatcher = std::shared_ptr<EventDispatcher>(new EventDispatcher(root));
    root->eventDispatcher_ = dispatcher;
    dispatcher->retainedRoot_ = std::move(root);
    return dispatcher;
}

std::shared_ptr<EventDispatcher> EventDispatcher::createForWindow(std::shared_ptr<Window> window) {
    auto dispatcher = std::shared_ptr<EventDispatcher>(new EventDispatcher(window));
    window->eventDispatcher_ = dispatcher;
    return dispatcher;
}

std::shared_ptr<EventDispatcher> EventDispatcher::eventDispatcherForView(const View &view) {
    const auto root = view.eventWindow();
    if (const auto window = std::dynamic_pointer_cast<Window>(root)) {
        return window->eventDispatcher();
    }
    return root ? root->eventDispatcher_.lock() : nullptr;
}

void EventDispatcher::performTouchContinuation(const std::shared_ptr<View> &overrideHitTestedView) {
    if (overrideHitTestedView && eventDispatcherForView(*overrideHitTestedView).get() != this) {
        throw std::invalid_argument("The touch continuation view must be in the dispatcher's window");
    }
    const auto lifetime = shared_from_this();
    const auto rootLifetime = rootView();
    if (!rootLifetime) {
        return;
    }
    gestures_->performTouchContinuation(overrideHitTestedView);
}

void EventDispatcher::runTouchContinuationActions() {
    const auto lifetime = shared_from_this();
    const auto rootLifetime = rootView();
    if (!rootLifetime) {
        return;
    }
    gestures_->runTouchContinuationActions();
    gestures_->nodeCoordinator().processUpdates();
    gestures_->finishUpdate();
}

void EventDispatcher::cancelPointer(uint64_t identifier) {
    Command command{CommandKind::Cancel};
    command.identifier = identifier;
    enqueue(std::move(command));
}

void EventDispatcher::dispatchTouches(TouchesFrame frame) {
    if (!std::isfinite(frame.timestamp)) {
        throw std::invalid_argument("Touch frame timestamp must be finite");
    }
    for (const auto &contact : frame.contacts) {
        if (!std::isfinite(contact.location.x) || !std::isfinite(contact.location.y) ||
            !std::isfinite(contact.pressure)) {
            throw std::invalid_argument("Touch coordinates and pressure must be finite");
        }
    }
    Command command{CommandKind::Touches};
    command.timestamp = frame.timestamp;
    command.frame = std::move(frame);
    enqueue(std::move(command));
}

void EventDispatcher::cancelAllPointers() {
    enqueue({CommandKind::CancelAll});
}

void EventDispatcher::update(double timestamp) {
    if (!std::isfinite(timestamp)) {
        throw std::invalid_argument("Update time must be finite");
    }
    Command command{CommandKind::Update};
    command.timestamp = timestamp;
    enqueue(std::move(command));
}

void EventDispatcher::enqueue(Command command) {
    const auto lifetime = shared_from_this();
    const auto rootLifetime = rootView();
    if (!rootLifetime) {
        return;
    }
    commands_.push_back(std::move(command));
    if (dispatching_) {
        return;
    }
    dispatching_ = true;
    try {
        while (!commands_.empty()) {
            const auto next = std::move(commands_.front());
            commands_.pop_front();
            if (next.kind == CommandKind::Touches || next.kind == CommandKind::Update ||
                next.kind == CommandKind::Scroll || next.kind == CommandKind::Transform) {
                clock_ = std::max(clock_, next.timestamp);
            }
            rootView()->layoutIfNeeded();
            if (next.kind != CommandKind::CancelAll && next.kind != CommandKind::Cancel &&
                next.kind != CommandKind::Hover && next.kind != CommandKind::PointerLock) {
                gestures_->advanceTime(next.timestamp);
            } else if (next.kind == CommandKind::Hover || next.kind == CommandKind::PointerLock) {
                // The coordinator's pending updates (a cancelled recognizer's reset) run before the hover
                // event, as UIKit's run loop processes them before it delivers the next event; the clock
                // does not advance.
                gestures_->advanceTime(clock_);
            }
            if (next.kind == CommandKind::Touches || next.kind == CommandKind::Update) {
                fireTimers(clock_);
            }
            if (next.kind == CommandKind::Touches) {
                // UIKit decides whether to send per digitizer event, across the scene's windows; UiUi
                // decides per window, so a window whose touches are all Stationary skips its update while
                // another window's touches change.
                if (updateTouchesWithDigitizerEventAndDetermineIfShouldSend(next.frame)) {
                    sendEvent();
                }
                finishDigitizerEventDispatch();
                updateHoverTouchForPointerTouches();
                updatePointerArbiterForPointerTouches(next.frame);
            } else if (next.kind == CommandKind::CancelAll) {
                cancelAllInputsOnEventRoutingScene();
            } else if (next.kind == CommandKind::Cancel) {
                if (const auto it = touches_.find(next.identifier); it != touches_.end()) {
                    cancelTouches({it->second});
                }
            } else if (next.kind == CommandKind::Scroll) {
                processScroll(next.scroll);
            } else if (next.kind == CommandKind::Hover) {
                processHover(next.hover);
            } else if (next.kind == CommandKind::PointerLock) {
                gestures_->hoverEvent()->setPointerLocked(next.identifier != 0);
                if (pointerArbiter_) {
                    pointerArbiter_->setPointerLocked(next.identifier != 0);
                }
            } else if (next.kind == CommandKind::Transform) {
                processTransform(next.transform);
            }
            gestures_->finishUpdate();
            if (next.kind == CommandKind::Update) {
                rootView()->updateAnimations(next.timestamp);
            }
        }
    } catch (...) {
        commands_.clear();
        touches_.clear();
        gestures_ = makeGestureEnvironment(gestures_->touchesEvent()->identifier());
        dispatching_ = false;
        throw;
    }
    dispatching_ = false;
}

void EventDispatcher::sendEvent() {
    const auto event = gestures_->touchesEvent();
    gestures_->updateForEvent(*event, rootView().get());
    sendTouchesForEvent();
    lastTouchTimestamp_ = event->timestamp();
}

void EventDispatcher::sendTouchesForEvent() {
    const auto event = gestures_->touchesEvent();
    const auto root = rootView();
    for (const auto &responder : event->respondersForWindow(root.get())) {
        if (const auto touches = event->touchesForResponder(*responder, TouchPhase::Began);
            !touches.empty()) {
            event->route_ = responderChain(responder);
            responder->touchesBegan(touches, *event);
        }
        if (const auto touches = event->touchesForResponder(*responder, TouchPhase::Moved);
            !touches.empty()) {
            event->route_ = responderChain(responder);
            responder->touchesMoved(touches, *event);
        }
        if (const auto touches = event->touchesForResponder(*responder, TouchPhase::Ended);
            !touches.empty()) {
            for (const auto &touch : touches) {
                touch->terminalPhaseSent_ = true;
            }
            event->route_ = responderChain(responder);
            responder->touchesEnded(touches, *event);
        }
        if (const auto touches = event->touchesForResponder(*responder, TouchPhase::Cancelled);
            !touches.empty()) {
            event->route_ = responderChain(responder);
            responder->touchesCancelled(touches, *event);
        }
    }
    event->route_.clear();
}

void EventDispatcher::cancelTouchesOrPresses(
    const Touches &touches,
    detail::TouchesEvent &event,
    bool includingGestures,
    const std::function<void(const std::vector<CancelledTouches> &)> &notificationBlock
) {
    if (touches.empty()) {
        return;
    }
    const auto lifetime = event.shared_from_this();
    std::vector<CancelledTouches> entries;
    const auto entryFor = [&](const std::shared_ptr<Responder> &responder,
                              const std::shared_ptr<GestureRecognizer> &recognizer) -> CancelledTouches & {
        auto it = std::find_if(entries.begin(), entries.end(), [&](const auto &entry) {
            return entry.responder == responder && entry.recognizer == recognizer;
        });
        if (it == entries.end()) {
            entries.push_back({responder, recognizer, {}});
            it = std::prev(entries.end());
        }
        return *it;
    };
    for (const auto &touch : touches) {
        touch->phase_ = TouchPhase::Cancelled;
        if (const auto responder = touch->view()) {
            entryFor(responder, nullptr).touches.push_back(touch);
        }
        if (includingGestures) {
            for (const auto &recognizer : touch->gestureRecognizers()) {
                entryFor(nullptr, recognizer).touches.push_back(touch);
            }
        }
    }
    if (notificationBlock) {
        notificationBlock(entries);
    }
    for (const auto &entry : entries) {
        for (const auto &touch : entry.touches) {
            if (entry.recognizer) {
                entry.recognizer->ignoreTouch(touch, event);
            }
            if (!touch->gestureRecognizers().empty()) {
                event.clearViewForTouch(touch);
            } else {
                event.removeTouch(touch);
            }
        }
    }
}

void EventDispatcher::cancelViewProcessingOfTouchesOrPresses(
    const Touches &touches, detail::TouchesEvent &event, const Touches &sendingCancelToViewsOf
) {
    cancelTouchesOrPresses(touches, event, false, [&](const std::vector<CancelledTouches> &entries) {
        for (const auto &entry : entries) {
            if (!entry.responder) {
                continue;
            }
            const bool sendsCancel =
                std::any_of(entry.touches.begin(), entry.touches.end(), [&](const auto &touch) {
                    return std::find(sendingCancelToViewsOf.begin(), sendingCancelToViewsOf.end(), touch) !=
                           sendingCancelToViewsOf.end();
                });
            if (sendsCancel) {
                event.route_ = responderChain(entry.responder);
                entry.responder->touchesCancelled(entry.touches, event);
            }
        }
    });
}

void EventDispatcher::addTimer(const std::shared_ptr<Timer> &timer) {
    if (!timer || !timer->isValid()) {
        throw std::invalid_argument("Only a valid timer can be scheduled");
    }
    if (timer->scheduled_) {
        throw std::logic_error("The timer is already scheduled");
    }
    timer->scheduled_ = true;
    timer->dispatcher_ = weak_from_this();
    timer->fireDate_ = clock_ + timer->interval_;
    timer->sequence_ = nextTimerSequence_++;
    timers_.push_back(timer);
    if (const auto root = rootView()) {
        root->layer()->setNeedsRedraw();
    }
}

void EventDispatcher::removeTimer(const Timer &timer) {
    std::erase_if(timers_, [&](const auto &entry) { return entry.get() == &timer; });
}

void EventDispatcher::fireTimers(double timestamp) {
    std::vector<std::shared_ptr<Timer>> due;
    for (const auto &timer : timers_) {
        if (timer->fireDate_ <= timestamp) {
            due.push_back(timer);
        }
    }
    std::sort(due.begin(), due.end(), [](const auto &a, const auto &b) {
        return a->fireDate_ != b->fireDate_ ? a->fireDate_ < b->fireDate_ : a->sequence_ < b->sequence_;
    });
    for (const auto &timer : due) {
        // A block that ran earlier in this pass may have invalidated or rescheduled the timer.
        if (!timer->scheduled_ || timer->dispatcher_.lock().get() != this || timer->fireDate_ > timestamp) {
            continue;
        }
        const auto block = timer->block_;
        if (timer->repeats_) {
            const double missed = std::floor((timestamp - timer->fireDate_) / timer->interval_);
            timer->fireDate_ += (missed + 1) * timer->interval_;
        } else {
            removeTimer(*timer);
            timer->scheduled_ = false;
            timer->valid_ = false;
            timer->dispatcher_.reset();
            timer->block_ = nullptr;
        }
        if (block) {
            block(*timer);
        }
    }
}

void EventDispatcher::cancelTouches(const Touches &touches) {
    const auto event = gestures_->touchesEvent();
    Touches cancelled;
    for (const auto &touch : touches) {
        const auto &allTouches = event->allTouches();
        if (std::find(allTouches.begin(), allTouches.end(), touch) != allTouches.end()) {
            cancelled.push_back(touch);
        }
    }
    cancelTouchesOrPresses(cancelled, *event, true, [&](const std::vector<CancelledTouches> &) {
        sendEvent();
    });
    for (const auto &touch : touches) {
        if (const auto it = touches_.find(touch->identifier()); it != touches_.end() && it->second == touch) {
            touches_.erase(it);
        }
    }
}

void EventDispatcher::cancelAllInputsOnEventRoutingScene() {
    cancelTouches(gestures_->touchesEvent()->allTouches());
    touches_.clear();
    gestures_->cancelAllGestureRecognizersAndRemoveAllHoverTouches();
    gestures_->removeGestureRecognizersFromWindows();
}

void EventDispatcher::clearTouchesOfView(const View &view) {
    const auto event = gestures_->touchesEvent();
    for (const auto &[identifier, touch] : touches_) {
        if (touch->view().get() != &view) {
            continue;
        }
        const auto recognizers = touch->gestureRecognizers();
        touch->gestureRecognizers_.clear();
        for (const auto &recognizer : recognizers) {
            if (recognizer->view().get() != &view) {
                touch->addGestureRecognizer(recognizer);
            }
        }
        if (!touch->gestureRecognizers().empty()) {
            touch->setResponder(nullptr);
        } else {
            event->removeTouch(touch);
        }
    }
}

uint32_t EventDispatcher::nextPathIndex() const {
    std::set<uint32_t> used;
    for (const auto &[identifier, touch] : touches_) {
        if (!isTerminal(touch->phase())) {
            used.insert(touch->pathIndex());
        }
    }
    uint32_t index = 0;
    while (used.contains(index)) {
        ++index;
    }
    return index;
}

std::shared_ptr<View> EventDispatcher::exclusiveTouchView() const {
    return gestures_->touchesEvent()->exclusiveTouchView();
}

bool EventDispatcher::touchCountsForWindow(const Touch &touch) const {
    const auto root = rootView();
    if (!root) {
        return true;
    }
    const auto bounds = root->bounds();
    const auto insets = root->safeAreaInsets();
    if (insets.top == 0 && insets.left == 0 && insets.bottom == 0 && insets.right == 0) {
        return true;
    }
    const ipr::Rect safe{
        bounds.origin.x + insets.left,
        bounds.origin.y + insets.top,
        bounds.size.width - insets.left - insets.right,
        bounds.size.height - insets.top - insets.bottom
    };
    const auto point = touch.location_;
    return point.x >= safe.origin.x && point.x < safe.origin.x + safe.size.width &&
           point.y >= safe.origin.y && point.y < safe.origin.y + safe.size.height;
}

void EventDispatcher::setTouchViewNilWithGestureCheck(const std::shared_ptr<Touch> &touch) {
    const auto &event = gestures_->touchesEvent();
    const auto view = touch->view();
    if (view && view->shouldApplyExclusiveTouch()) {
        const bool existingTouchOutsideView =
            std::any_of(touches_.begin(), touches_.end(), [&](const auto &entry) {
                const auto other = entry.second->view();
                return entry.second != touch && other && !view->isDescendantOfView(other);
            });
        if (existingTouchOutsideView) {
            event->clearViewForTouch(touch);
            return;
        }
    }
    if (view && event->anyInterestedGestureRecognizersForTouchInView(view)) {
        event->addTouch(touch);
    }
    event->clearViewForTouch(touch);
}

void EventDispatcher::countTapForNewTouch(const std::shared_ptr<Touch> &touch, double timestamp) {
    constexpr double tapInterval = 0.35;
    constexpr double tapDuration = 0.75;
    constexpr double tapDistance = 45;
    const auto location = touch->location_;
    std::shared_ptr<TouchData> series;
    std::erase_if(touchData_, [&](const auto &data) {
        const double deadline = data->lastTouchUpTimestamp + tapInterval;
        if (timestamp > deadline + tapDuration) {
            return true;
        }
        if (!series && timestamp <= deadline && data->touchIsValidTap &&
            std::abs(location.x - data->startTouchDownLocation.x) < tapDistance &&
            std::abs(location.y - data->startTouchDownLocation.y) < tapDistance) {
            series = data;
        }
        return false;
    });
    if (!series) {
        series = std::make_shared<TouchData>();
        series->startTouchDownLocation = location;
        series->lastTouchUpTimestamp = timestamp;
        series->touchIsValidTap = true;
        touchData_.push_back(series);
    }
    series->lastTouch = touch;
    series->lastTouchDownTimestamp = timestamp;
    ++series->lastTapCount;
    touch->isTap_ = series->touchIsValidTap;
    touch->tapCount_ = series->lastTapCount;
}

void EventDispatcher::updateTouchTapCount(Touch &touch, bool checkLocation, double timestamp) {
    constexpr double tapDuration = 0.75;
    constexpr double tapDistance = 45;
    const auto it = std::find_if(touchData_.begin(), touchData_.end(), [&](const auto &data) {
        return data->lastTouch.lock().get() == &touch;
    });
    if (it != touchData_.end()) {
        const auto series = *it;
        const auto location = touch.location_;
        const bool invalid =
            series->touchIsValidTap &&
            (timestamp > series->lastTouchDownTimestamp + tapDuration ||
             (checkLocation && (std::abs(location.x - series->startTouchDownLocation.x) >= tapDistance ||
                                std::abs(location.y - series->startTouchDownLocation.y) >= tapDistance)));
        if (invalid) {
            series->touchIsValidTap = false;
            touch.isTap_ = false;
        }
        if (touch.phase_ == TouchPhase::Ended) {
            series->lastTouchUpTimestamp = timestamp;
            series->lastTouch.reset();
        }
        if (invalid) {
            touchData_.erase(std::find(touchData_.begin(), touchData_.end(), series));
        }
    }
    if (touch.phase_ == TouchPhase::Ended && !touch.isTap_) {
        touch.tapCount_ = 0;
    }
}

void EventDispatcher::startNewTouch(const TouchContact &contact, double timestamp) {
    const auto route = routeAt(contact.location);
    if (route.empty()) {
        return;
    }
    const auto &view = route.front();
    auto touch = std::make_shared<Touch>();
    touch->identifier_ = contact.identifier;
    touch->phase_ = TouchPhase::Began;
    touch->type_ = contact.kind;
    touch->isPointerTouch_ = contact.kind == TouchType::IndirectPointer;
    touch->timestamp_ = timestamp;
    touch->force_ = contact.pressure;
    touch->buttons_ = static_cast<uint32_t>(gestures_->touchesEvent()->buttonMask());
    touch->modifiers_ = static_cast<uint32_t>(gestures_->touchesEvent()->modifierFlags());
    touch->screenEdge_ = contact.screenEdge;
    touch->pathIndex_ = contact.pathIndex.value_or(nextPathIndex());
    touch->location_ = contact.location;
    touch->previousLocation_ = contact.location;
    touch->responder_ = view;
    touch->root_ = rootView();
    countTapForNewTouch(touch, timestamp);
    // The touch maps' other touches: every touch of the window in the touch map, those that ended in this
    // frame included.
    bool touchInView = false;
    bool touchInWindow = false;
    for (const auto &[identifier, other] : touches_) {
        const auto otherView = other->view();
        if (otherView == view && touchCountsForWindow(*other)) {
            touchInView = true;
        }
        if ((otherView || !other->gestureRecognizers().empty()) && touchCountsForWindow(*other)) {
            touchInWindow = true;
        }
    }
    touches_[contact.identifier] = touch;
    const auto &event = gestures_->touchesEvent();
    if (touchInWindow) {
        if (touchInView) {
            if (!view->isMultipleTouchEnabled()) {
                setTouchViewNilWithGestureCheck(touch);
            }
            return;
        }
        touch->isFirstTouchForView_ = true;
        if (!touchCountsForWindow(*touch)) {
            return;
        }
        if (view->shouldApplyExclusiveTouch()) {
            setTouchViewNilWithGestureCheck(touch);
        }
        if (event->exclusiveTouchView()) {
            setTouchViewNilWithGestureCheck(touch);
        }
        return;
    }
    touch->isFirstTouchForView_ = true;
    // A touch on the view without a touch in the window is an inconsistency UIKit only logs.
    if (!touchCountsForWindow(*touch) || touchInView) {
        return;
    }
    if (view->shouldApplyExclusiveTouch()) {
        event->setExclusiveTouchView(view);
        event->setHasExclusiveTouchWindow(true);
    }
}

bool EventDispatcher::updateTouchesWithDigitizerEventAndDetermineIfShouldSend(const TouchesFrame &frame) {
    // A host that reports a new contact under an identifier still in use: the previous touch is cancelled
    // before the frame replaces it.
    for (const auto &contact : frame.contacts) {
        if (contact.phase == PointerPhase::Began) {
            if (const auto it = touches_.find(contact.identifier); it != touches_.end()) {
                cancelTouches({it->second});
            }
        }
    }
    auto &event = *gestures_->touchesEvent();
    event.clearTouches();
    event.setTimestamps(frame.timestamp, std::max(clock_, frame.timestamp));
    event.buttonMask_ = frame.buttonMask;
    event.modifierFlags_ = frame.modifierFlags;
    const double timestamp = frame.timestamp;
    std::set<uint64_t> present;
    // A lifted contact's touch becomes Ended, or Cancelled when the frame cancels it. The tap count
    // follows each update of a touch the frame reports and each cancellation. UiUi also ends a touch whose
    // contact is missing, updating it without changing its location.
    const auto end = [&](Touch &touch, PointerPhase phase, const TouchContact *contact) {
        touch.previousLocation_ = touch.location_;
        if (contact) {
            touch.location_ = contact->location;
            touch.force_ = contact->pressure;
        }
        touch.timestamp_ = timestamp;
        touch.phase_ = phase == PointerPhase::Cancelled ? TouchPhase::Cancelled : TouchPhase::Ended;
        updateTouchTapCount(touch, contact && phase != PointerPhase::Cancelled, timestamp);
    };
    for (const auto &contact : frame.contacts) {
        present.insert(contact.identifier);
        const auto it = touches_.find(contact.identifier);
        const bool live = it != touches_.end() && !isTerminal(it->second->phase());
        if (isTerminal(contact.phase)) {
            if (live) {
                end(*it->second, contact.phase, &contact);
            }
            continue;
        }
        if (!live) {
            // UIKit starts a touch for any contact without one. The hosts report each contact's start
            // explicitly, and a contact whose touch was cancelled stays without a touch until it lifts.
            if (contact.phase == PointerPhase::Began) {
                startNewTouch(contact, timestamp);
            }
            continue;
        }
        auto &touch = *it->second;
        const bool changed = contact.location.x != touch.location_.x ||
                             contact.location.y != touch.location_.y || contact.pressure != touch.force_;
        touch.previousLocation_ = touch.location_;
        touch.location_ = contact.location;
        touch.force_ = contact.pressure;
        touch.buttons_ = static_cast<uint32_t>(frame.buttonMask);
        touch.modifiers_ = static_cast<uint32_t>(frame.modifierFlags);
        touch.screenEdge_ = contact.screenEdge;
        touch.timestamp_ = timestamp;
        if (changed && (touch.phase_ == TouchPhase::Began || touch.phase_ == TouchPhase::Stationary)) {
            touch.phase_ = TouchPhase::Moved;
        }
        updateTouchTapCount(touch, true, timestamp);
    }
    for (auto &[identifier, touch] : touches_) {
        if (!isTerminal(touch->phase()) && !present.contains(identifier)) {
            end(*touch, PointerPhase::Ended, nullptr);
        }
    }
    // _AddTouchToEventAndDetermineIfNeedsCancel for every touch of the frame.
    for (const auto &[identifier, touch] : touches_) {
        event.addTouch(touch);
    }
    const auto &touches = event.allTouches();
    return std::any_of(touches.begin(), touches.end(), [](const auto &touch) {
        return touch->phase() != TouchPhase::Stationary;
    });
}

void EventDispatcher::finishDigitizerEventDispatch() {
    for (const auto &touch : gestures_->touchesEvent()->allTouches()) {
        if (touch->phase_ == TouchPhase::Began || touch->phase_ == TouchPhase::Moved) {
            touch->phase_ = TouchPhase::Stationary;
        }
    }
    // The touches whose contacts lifted leave the event and the touch map.
    const auto &event = gestures_->touchesEvent();
    for (auto it = touches_.begin(); it != touches_.end();) {
        if (isTerminal(it->second->phase())) {
            event->removeTouch(it->second);
            it = touches_.erase(it);
        } else {
            ++it;
        }
    }
    // The windows that are no longer exclusive-touch.
    if (event->hasExclusiveTouchWindow()) {
        const bool keeps = std::any_of(touches_.begin(), touches_.end(), [](const auto &entry) {
            return entry.second->view() || !entry.second->gestureRecognizers().empty();
        });
        if (!keeps) {
            event->setExclusiveTouchView(nullptr);
            event->setHasExclusiveTouchWindow(false);
        }
    }
}

std::vector<std::shared_ptr<View>> EventDispatcher::routeAt(ipr::Point location) {
    std::vector<std::shared_ptr<View>> route;
    for (auto view = rootView()->hitTest(location); view; view = view->superview()) {
        route.push_back(view);
        if (view == rootView()) {
            break;
        }
    }
    if (route.empty() || route.back() != rootView()) {
        return {};
    }
    return route;
}

void EventDispatcher::dispatchScroll(ScrollFrame frame) {
    const auto nonAccelerated = frame.nonAcceleratedDelta.value_or(frame.delta);
    if (!std::isfinite(frame.location.x) || !std::isfinite(frame.location.y) ||
        !std::isfinite(frame.delta.x) || !std::isfinite(frame.delta.y) || !std::isfinite(nonAccelerated.x) ||
        !std::isfinite(nonAccelerated.y) || !std::isfinite(frame.timestamp)) {
        throw std::invalid_argument("Scroll input must be finite");
    }
    Command command{CommandKind::Scroll};
    command.timestamp = frame.timestamp;
    command.scroll = frame;
    enqueue(std::move(command));
}

void EventDispatcher::dispatchTransform(TransformFrame frame) {
    if (!std::isfinite(frame.location.x) || !std::isfinite(frame.location.y) ||
        !std::isfinite(frame.scaleDelta) || !std::isfinite(frame.rotationDelta) ||
        !std::isfinite(frame.translationDelta.x) || !std::isfinite(frame.translationDelta.y) ||
        !std::isfinite(frame.timestamp)) {
        throw std::invalid_argument("Transform input must be finite");
    }
    Command command{CommandKind::Transform};
    command.timestamp = frame.timestamp;
    command.transform = frame;
    enqueue(std::move(command));
}

void EventDispatcher::processScroll(const ScrollFrame &frame) {
    const auto lifetime = shared_from_this();
    const auto root = rootView();
    if (!root) {
        return;
    }
    const auto event = gestures_->scrollEvent();
    event->setHIDEvent(frame, root, std::max(clock_, frame.timestamp));
    if (event->shouldSendEvent()) {
        gestures_->updateForEvent(*event, root.get());
        // Clear gesture recognizers from windows once a scroll phase ends or cancels.
        const auto phase = event->phase();
        if (phase == ScrollPhase::None || phase == ScrollPhase::Ended || phase == ScrollPhase::Cancelled) {
            event->removeGestureRecognizersFromWindows();
        }
    }
    event->cleanupAfterDispatch();
    event->clearHIDEvent();
}

void EventDispatcher::processTransform(const TransformFrame &frame) {
    const auto lifetime = shared_from_this();
    const auto root = rootView();
    if (!root) {
        return;
    }
    const auto event = gestures_->transformEvent();
    event->setHIDEvent(frame, root, std::max(clock_, frame.timestamp));
    gestures_->updateForEvent(*event, root.get());
    // Clear gesture recognizers from windows once a transform phase ends or cancels.
    const auto phase = event->phase();
    if (phase == TransformPhase::None || phase == TransformPhase::Ended ||
        phase == TransformPhase::Cancelled) {
        event->removeGestureRecognizersFromWindows();
    }
}

void EventDispatcher::dispatchHover(HoverFrame frame) {
    if (!std::isfinite(frame.location.x) || !std::isfinite(frame.location.y) ||
        !std::isfinite(frame.timestamp)) {
        throw std::invalid_argument("Hover input must be finite");
    }
    Command command{CommandKind::Hover};
    command.timestamp = frame.timestamp;
    command.hover = frame;
    enqueue(std::move(command));
}

void EventDispatcher::setPointerLocked(bool locked) {
    Command command{CommandKind::PointerLock};
    command.identifier = locked ? 1 : 0;
    enqueue(std::move(command));
}

void EventDispatcher::updateHoverTouch(const HoverFrame &frame) {
    const auto &event = gestures_->hoverEvent();
    auto touch = event->hoverTouch();
    if (frame.exited) {
        if (touch) {
            touch->phase_ = TouchPhase::RegionExited;
            event->addHasOutstandingUpdateTouch(touch);
        }
        return;
    }
    const bool pressed = std::any_of(touches_.begin(), touches_.end(), [](const auto &entry) {
        return entry.second->type() == TouchType::IndirectPointer && !isTerminal(entry.second->phase());
    });
    if (touch) {
        if (!pressed) {
            if (touch->phase_ <= TouchPhase::Cancelled) {
                touch->clearForReenteringHoverInWindow(rootView());
            }
            touch->phase_ = TouchPhase::RegionMoved;
            touch->timestamp_ = frame.timestamp;
            touch->previousLocation_ = touch->location_;
            touch->location_ = frame.location;
            touch->modifiers_ = frame.modifiers;
            touch->buttons_ = static_cast<uint32_t>(frame.buttonMask);
        }
        event->addHasOutstandingUpdateTouch(touch);
        return;
    }
    touch = std::make_shared<Touch>();
    touch->identifier_ = kHoverTouchIdentifier;
    touch->timestamp_ = frame.timestamp;
    touch->phase_ = TouchPhase::RegionEntered;
    touch->type_ = TouchType::IndirectPointer;
    touch->isPointerTouch_ = true;
    touch->root_ = rootView();
    touch->location_ = frame.location;
    touch->previousLocation_ = frame.location;
    touch->modifiers_ = frame.modifiers;
    touch->buttons_ = static_cast<uint32_t>(frame.buttonMask);
    event->setHoverTouch(touch);
    event->addHasOutstandingUpdateTouch(touch);
}

void EventDispatcher::updateHoverTouchForPointerTouches() {
    const auto touch = gestures_->hoverEvent()->hoverTouch();
    if (!touch) {
        return;
    }
    for (const auto &[identifier, pressed] : touches_) {
        if (pressed->type() == TouchType::IndirectPointer) {
            touch->phase_ = pressed->phase();
            return;
        }
    }
    // The press ended in the frame (it left the touch map): the hover touch keeps the end until it
    // hovers again.
    if (touch->phase_ == TouchPhase::Began || touch->phase_ == TouchPhase::Moved ||
        touch->phase_ == TouchPhase::Stationary) {
        touch->phase_ = TouchPhase::Ended;
    }
}

void EventDispatcher::processHover(const HoverFrame &frame) {
    const auto lifetime = shared_from_this();
    const auto root = rootView();
    if (!root) {
        return;
    }
    const auto event = gestures_->hoverEvent();
    updateHoverTouch(frame);
    const auto touch = event->hoverTouch();
    if (!touch) {
        return;
    }
    event->setTimestamps(frame.timestamp, std::max(clock_, frame.timestamp));
    event->setButtonMask(frame.buttonMask);
    event->setModifierFlags(static_cast<KeyModifierFlags>(frame.modifiers));
    event->setNeedsUpdateForWindow(root.get());
    gestures_->updateForEvent(*event, root.get());
    event->didSendEvent();
    if (touch->phase() == TouchPhase::RegionExited && event->hoverTouch() == touch) {
        event->removeHoverTouch();
    }
    // UiUi design: the drawn pointer follows the hover.
    pointerArbiter()->pointerDidMove(frame.location, frame.exited, false);
}

void EventDispatcher::updatePointerArbiterForPointerTouches(const TouchesFrame &frame) {
    // UiUi design: the drawn pointer follows a pressed pointer, whose frames are touches.
    for (const auto &contact : frame.contacts) {
        if (contact.kind != PointerKind::IndirectPointer) {
            continue;
        }
        const bool pressed = contact.phase != PointerPhase::Ended && contact.phase != PointerPhase::Cancelled;
        pointerArbiter()->pointerDidMove(contact.location, false, pressed);
        return;
    }
}

const std::shared_ptr<detail::PointerArbiter> &EventDispatcher::pointerArbiter() {
    if (!pointerArbiter_) {
        pointerArbiter_ = std::make_shared<detail::PointerArbiter>(rootView());
    }
    return pointerArbiter_;
}

void EventDispatcher::updateDrawnPointer() {
    if (pointerArbiter_) {
        pointerArbiter_->updateDrawnPointer();
    }
}

bool EventDispatcher::dispatchKey(KeyEvent event) {
    const auto lifetime = shared_from_this();
    const auto root = rootView();
    if (!root) {
        return false;
    }
    const auto window = std::dynamic_pointer_cast<Window>(root);
    std::shared_ptr<Responder> target = window ? window->firstResponder() : nullptr;
    if (!target) {
        target = root;
    }
    std::vector<std::shared_ptr<Responder>> route;
    std::unordered_set<const Responder *> visited;
    for (auto responder = target; responder && visited.insert(responder.get()).second;
         responder = responder->nextResponder()) {
        route.push_back(responder);
    }
    for (const auto &responder : route) {
        if (responder->handleKeyEvent(event)) {
            return true;
        }
    }
    return false;
}

} // namespace uiui
