//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Gestures/GestureRecognizer.h"
#include <stdexcept>
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Internal/HoverEvent/HoverEvent.h"
#include "UiUi/Events/Internal/TouchesEvent/TouchesEvent.h"
#include "UiUi/Gestures/Internal/GestureDelayedEventComponentDispatcher/GestureDelayedEventComponentDispatcher.h"
#include "UiUi/Gestures/Internal/GestureEnvironment.h"
#include "UiUi/Gestures/Internal/GestureNodeCoordinator/GestureNodeCoordinator.h"
#include "UiUi/Views/View/View.h"
#include <algorithm>
#include <limits>
#include <utility>

namespace uiui {

// The node is created with the default relations and _setCanExcludeWithActiveRequirements:YES. UIKit also
// sets the node's delegate here; a C++ object has no shared owner in its constructor, so UiUi sets it with
// the container (updateContainer), before the recognizer can reach a coordinator.
GestureRecognizer::GestureRecognizer() : node_(detail::GestureNode::create()) {
    setCanExcludeWithActiveRequirements(true);
}

GestureRecognizer::~GestureRecognizer() {
    enqueueDelayedTouchesToSend();
    if (gestureEnvironment_) {
        gestureEnvironment_->forgetGestureRecognizer(*this);
    }
    if (const auto coordinator = node_->coordinator()) {
        coordinator->removeNodeOfDestroyedRecognizer(*node_);
    }
}

void GestureRecognizer::setEnabled(bool value) {
    node_->setDisabled(!value);
}

GestureState GestureRecognizer::state() const {
    const bool inside = node_->isInsideUpdateCallback();
    const auto &phase = inside ? node_->phase() : node_->latestPhase();
    switch (phase.kind) {
        case detail::GesturePhaseKind::Idle:
        case detail::GesturePhaseKind::Possible:
            return GestureState::Possible;
        case detail::GesturePhaseKind::Blocked:
        case detail::GesturePhaseKind::Active:
            return (inside ? node_->hasReportedBegan() : node_->hasEnqueuedChange()) ? GestureState::Changed
                                                                                     : GestureState::Began;
        case detail::GesturePhaseKind::Ended:
            return GestureState::Ended;
        case detail::GesturePhaseKind::Failed:
            return node_->hasReportedBegan() ? GestureState::Cancelled : GestureState::Failed;
    }
    return GestureState::Possible;
}

void GestureRecognizer::setState(GestureState state) {
    switch (state) {
        case GestureState::Began:
        case GestureState::Changed:
        case GestureState::Ended:
            node_->updateWithValue(state == GestureState::Ended);
            break;
        case GestureState::Cancelled:
        case GestureState::Failed:
            node_->failWithReason();
            break;
        case GestureState::Possible:
            break;
    }
}

Touches GestureRecognizer::activeTouches() const {
    Touches touches;
    for (const auto &[identifier, weak] : activeTouches_) {
        if (auto touch = weak.lock()) {
            touches.push_back(std::move(touch));
        }
    }
    return touches;
}

std::shared_ptr<const Event> GestureRecognizer::activeEventOfType(EventType type) const {
    switch (type) {
        case EventType::Touches:
            return activeTouchesEvent_.lock();
        case EventType::Hover:
            return activeHoverEvent_.lock();
        case EventType::Scroll:
            return activeScrollEvent_.lock();
        case EventType::Transform:
            return activeTransformEvent_.lock();
    }
    return nullptr;
}

std::shared_ptr<const Event> GestureRecognizer::activeTouchesEvent() const {
    return activeTouchesEvent_.lock();
}

Touches GestureRecognizer::activeEventTouches() const {
    const auto event = activeTouchesEvent_.lock();
    return event ? event->touchesForGestureRecognizer(*this) : Touches{};
}

size_t GestureRecognizer::numberOfTouches() const {
    return activeEventTouches().size();
}

std::optional<ipr::Point> GestureRecognizer::locationInView(const std::shared_ptr<View> &target) const {
    const auto touches = activeEventTouches();
    if (touches.empty()) {
        return ipr::Point{};
    }
    double sumX = 0.0;
    double sumY = 0.0;
    for (const auto &touch : touches) {
        const auto location = touch->locationInView(target);
        if (!location) {
            return std::nullopt;
        }
        sumX += location->x;
        sumY += location->y;
    }
    const double count = static_cast<double>(touches.size());
    return ipr::Point{sumX / count, sumY / count};
}

std::optional<ipr::Point>
GestureRecognizer::locationOfTouchInView(size_t index, const std::shared_ptr<View> &target) const {
    auto touches = activeEventTouches();
    if (index >= touches.size()) {
        throw std::out_of_range("Touch index beyond the recognizer's touch count");
    }
    std::stable_sort(touches.begin(), touches.end(), [](const auto &a, const auto &b) {
        return a->pathIndex() < b->pathIndex();
    });
    return touches[index]->locationInView(target);
}

namespace {
detail::GestureRelation staticFailureRequirement(const detail::GestureNode &node) {
    return {
        detail::GestureRelationType::FailureRequirement,
        detail::GestureRelationDirection::Outgoing,
        detail::GestureRelationRole::Regular,
        node.identifier(),
        detail::GestureRelationPosition::SameBranch,
    };
}
} // namespace

// The four _accepts…FailureDependent/Requirement checks UIKit makes first accept every pair UiUi forms;
// they are added when a recognizer needs them. A null recognizer is a programming error in UiUi.
void GestureRecognizer::requireFailureOf(const std::shared_ptr<GestureRecognizer> &other) {
    if (!other) {
        throw std::invalid_argument("A gesture failure requirement must reference a recognizer");
    }
    if (other.get() == this) {
        return;
    }
    for (const auto &weak : requirements_) {
        if (weak.lock() == other) {
            return;
        }
    }
    requirements_.push_back(other);
    node_->addRelation(staticFailureRequirement(*other->node_));
}

// The classic re-resolution after the removal is skipped on the framework path; the coordinator removes
// the edge and propagates the requirement's result for the pair at once.
void GestureRecognizer::removeFailureRequirement(const std::shared_ptr<GestureRecognizer> &other) {
    if (!other) {
        return;
    }
    std::erase_if(requirements_, [&](const auto &weak) { return weak.expired() || weak.lock() == other; });
    node_->removeRelation(staticFailureRequirement(*other->node_));
}

bool GestureRecognizer::hasUnmetFailureRequirements() const {
    const auto coordinator = node_->coordinator();
    return coordinator && coordinator->blockingRequirement(*node_);
}

bool GestureRecognizer::isActive() const {
    const auto current = state();
    const bool receiving = current == GestureState::Possible || current == GestureState::Began ||
                           current == GestureState::Changed;
    return receiving && isEnabled() && delivered_ && view() != nullptr;
}

bool GestureRecognizer::isRecognizing() const {
    const auto current = state();
    return current == GestureState::Began || current == GestureState::Changed;
}

std::shared_ptr<GestureRecognizer>
GestureRecognizer::gestureRecognizerForNode(const detail::GestureNode &node) {
    return std::dynamic_pointer_cast<GestureRecognizer>(node.delegate());
}

void GestureRecognizer::updateContainer() {
    if (const auto lifetime = weak_from_this().lock()) {
        node_->setDelegate(lifetime);
        node_->setContainer(
            view() ? std::weak_ptr<detail::GestureNodeContainer>(lifetime)
                   : std::weak_ptr<detail::GestureNodeContainer>()
        );
    } else {
        node_->setContainer({});
    }
}

int GestureRecognizer::depthFirstCompare(const GestureRecognizer &other) const {
    const auto container = view();
    const auto otherContainer = other.view();
    if (container && otherContainer) {
        if (const auto result = container->compareGestureRecognizerContainer(*otherContainer)) {
            return result;
        }
        if (container != otherContainer) {
            return 0;
        }
        const auto recognizers = container->gestureRecognizers();
        const auto index = [&](const GestureRecognizer *recognizer) {
            return std::find_if(
                       recognizers.begin(),
                       recognizers.end(),
                       [&](const auto &candidate) { return candidate.get() == recognizer; }
                   ) -
                   recognizers.begin();
        };
        return index(this) < index(&other) ? -1 : 1;
    }
    if (!container) {
        return 1;
    }
    return otherContainer ? 0 : -1;
}

size_t GestureRecognizer::indexOfGestureNode(const detail::GestureNode &node) const {
    const auto recognizer = gestureRecognizerForNode(node);
    const auto owner = view();
    if (!recognizer || !owner) {
        return std::numeric_limits<size_t>::max();
    }
    const auto recognizers = owner->gestureRecognizers();
    return static_cast<size_t>(
        std::find(recognizers.begin(), recognizers.end(), recognizer) - recognizers.begin()
    );
}

bool GestureRecognizer::isDescendantOfContainer(
    const detail::GestureNodeContainer &, const detail::GestureNode &referenceNode
) const {
    const auto recognizer = gestureRecognizerForNode(referenceNode);
    return recognizer && uiui::isDescendantOfContainer(view(), recognizer->view(), nullptr);
}

bool GestureRecognizer::isDeeperThanContainer(
    const detail::GestureNodeContainer &, const detail::GestureNode &referenceNode
) const {
    const auto recognizer = gestureRecognizerForNode(referenceNode);
    return recognizer && depthFirstCompare(*recognizer) == 1;
}

// Before the role switch, a globally scoped pair whose windows belong to different scenes has no role.
std::optional<detail::GestureRelationRole> GestureRecognizer::gestureNode(
    detail::GestureNode &, detail::GestureNodeRelationType relationType, detail::GestureNode &relatedNode
) {
    const auto other = gestureRecognizerForNode(relatedNode);
    if (!other) {
        return std::nullopt;
    }
    if (globallyScoped() || other->globallyScoped()) {
        const auto sceneOf = [](const GestureRecognizer &recognizer) -> std::shared_ptr<WindowScene> {
            const auto owner = recognizer.view();
            const auto window = owner ? owner->window() : nullptr;
            return window ? window->windowScene() : nullptr;
        };
        if (sceneOf(*this) != sceneOf(*other)) {
            return std::nullopt;
        }
    }
    const auto role = [](bool regular) {
        return regular ? detail::GestureRelationRole::Regular : detail::GestureRelationRole::Blocking;
    };
    switch (relationType) {
        case detail::GestureNodeRelationType::CanExclude:
            return role(canPrevent(other) && delegateCanPrevent(other));
        case detail::GestureNodeRelationType::CanBeExcluded:
            return role(canBePreventedBy(other) && delegateCanBePreventedBy(other));
        case detail::GestureNodeRelationType::CanExcludeActive:
            return role(canCancel(other) && delegateCanCancel(other));
        case detail::GestureNodeRelationType::CanBeExcludedWhenActive:
            return role(canBeCancelledBy(other) || delegateCanBeCancelledBy(other));
        case detail::GestureNodeRelationType::RequiresFailure:
            if (needsDynamicFailureRequirementForGestureRecognizer(*other)) {
                return detail::GestureRelationRole::Regular;
            }
            return std::nullopt;
        case detail::GestureNodeRelationType::RequiredToFail:
            if (needsDynamicDependentRequirementForGestureRecognizer(*other)) {
                return detail::GestureRelationRole::Regular;
            }
            return std::nullopt;
    }
    return std::nullopt;
}

bool GestureRecognizer::gestureNodeShouldActivate(detail::GestureNode &) {
    return shouldBegin();
}

void GestureRecognizer::gestureNodeWillUnblock(detail::GestureNode &) {
    willBeginAfterSatisfyingFailureRequirements_ = true;
}

// Began, Changed and Ended update the recognizer for its events; a failure with a terminated reason first
// removes the recognizer from its events with a cancellation (-[UIEvent
// _removeGestureRecognizersSendingCancelledEvent:]); idle resets the recognizer.
void GestureRecognizer::gestureNode(detail::GestureNode &, const detail::GesturePhase &phase) {
    const auto lifetime = shared_from_this();
    switch (phase.kind) {
        case detail::GesturePhaseKind::Blocked:
        case detail::GesturePhaseKind::Active:
        case detail::GesturePhaseKind::Ended:
            updateGestureForActiveEvents();
            break;
        case detail::GesturePhaseKind::Failed:
            if (detail::gestureFailureTypeIsTerminated(phase.failureReason) && gestureEnvironment_) {
                gestureEnvironment_->removeGestureRecognizerSendingCancelledEvent(*this);
            }
            updateGestureForActiveEvents();
            break;
        case detail::GesturePhaseKind::Idle:
            resetGestureRecognizer();
            break;
        case detail::GesturePhaseKind::Possible:
            break;
    }
}

void GestureRecognizer::updateGestureForActiveEvents() {
    const auto lifetime = shared_from_this();
    const auto dispatcher = delayedEventComponentDispatcher();
    const auto event = activeTouchesEvent_.lock();
    const bool unmet = hasUnmetFailureRequirements();
    const auto current = state();
    const bool recognizing =
        current == GestureState::Began || current == GestureState::Changed || current == GestureState::Ended;
    if (!recognizing || unmet) {
        if (current == GestureState::Cancelled || current == GestureState::Failed) {
            if (current == GestureState::Cancelled && actionSent_) {
                sendActions();
            }
            enqueueDelayedTouchesToSend();
            ignoreActiveEvents();
            return;
        }
        delayTouchesForEventIfNeeded(event);
        return;
    }
    if (willBeginAfterSatisfyingFailureRequirements_) {
        willBeginAfterSatisfyingFailureRequirements_ = false;
        willBeginAfterSatisfyingFailureRequirements();
    }
    sendActions();
    if (cancelsPointersInView_ && dispatcher && event) {
        dispatcher->cancelDelayedTouches(delayedTouches_, event->touchesForGestureRecognizer(*this), *event);
    }
    clearDelayedTouches();
    if (current == GestureState::Ended) {
        ignoreActiveEvents();
    }
}

void GestureRecognizer::sendActions() {
    const auto current = state();
    if (isPaused() && (current == GestureState::Possible || current == GestureState::Began ||
                       current == GestureState::Changed)) {
        return;
    }
    if (current == GestureState::Ended || current == GestureState::Cancelled) {
        if (terminalActionSent_) {
            return;
        }
        terminalActionSent_ = true;
    }
    actionSent_ = true;
    if (!targets_.empty()) {
        sendTargetActions();
    }
}

namespace {
// The pair's target is alive and is the object `object` designates, owned by `target`'s owner (aliasing
// pointers that share one owner but designate different objects are different targets).
bool sameObject(
    const std::weak_ptr<void> &stored,
    const void *storedObject,
    const std::shared_ptr<void> &target,
    const void *object
) {
    return !stored.expired() && storedObject == object && !stored.owner_before(target) &&
           !target.owner_before(stored);
}
} // namespace

// A pair matches when its action is the same and its target loads as the same object. Nothing is added for
// a null target (UIKit also ignores a nil action, which a C++ member pointer cannot be here).
void GestureRecognizer::addTargetAction(
    const std::shared_ptr<void> &target, const void *object, const GestureRecognizerAction &action
) {
    if (!target) {
        return;
    }
    if (!action.accepts_(*this)) {
        throw std::invalid_argument("The action takes a recognizer class this recognizer does not belong to");
    }
    for (const auto &entry : targets_) {
        if (entry.action == action && sameObject(entry.target, entry.object, target, object)) {
            return;
        }
    }
    targets_.push_back({target, object, action});
}

void GestureRecognizer::removeTargetAction(
    const std::shared_ptr<void> &target,
    const void *object,
    const std::optional<GestureRecognizerAction> &action
) {
    std::erase_if(targets_, [&](const Target &entry) {
        if (target && !entry.target.expired() && !sameObject(entry.target, entry.object, target, object)) {
            return false;
        }
        return !action || entry.action == *action;
    });
}

void GestureRecognizer::sendTargetActions() {
    const auto lifetime = shared_from_this();
    if (targets_.size() == 1) {
        const auto target = targets_.back();
        sendActionWithGestureRecognizer(target);
        return;
    }
    const auto targets = targets_;
    for (const auto &target : targets) {
        sendActionWithGestureRecognizer(target);
    }
}

void GestureRecognizer::sendActionWithGestureRecognizer(const Target &target) {
    if (const auto object = target.target.lock()) {
        target.action.perform_(target.action.bytes_.data(), object.get(), *this);
    }
}

void GestureRecognizer::ignoreActiveEvents() {
    const auto lifetime = shared_from_this();
    if (const auto event = activeTouchesEvent_.lock()) {
        const auto touches = event->touchesForGestureRecognizer(*this);
        for (const auto &touch : touches) {
            ignoreTouch(touch, *event);
        }
    }
    if (gestureEnvironment_) {
        gestureEnvironment_->ignoreActiveEvents(*this);
    }
}

void GestureRecognizer::ignoreTouch(const std::shared_ptr<Touch> &touch, const Event &event) {
    if (!touch) {
        return;
    }
    const auto lifetime = shared_from_this();
    const auto it =
        std::find_if(delayedTouches_.begin(), delayedTouches_.end(), [&](const auto &delayedTouch) {
            return delayedTouch->touch == touch;
        });
    if (it != delayedTouches_.end()) {
        const auto delayedTouch = *it;
        delayedTouches_.erase(it);
        if (const auto dispatcher = delayedEventComponentDispatcher()) {
            dispatcher->enqueueDelayedTouchToSend(delayedTouch);
        }
    }
    // The touches event a recognizer receives touches in is its window's mutable event.
    if (const auto *touchesEvent = dynamic_cast<const detail::TouchesEvent *>(&event)) {
        const_cast<detail::TouchesEvent *>(touchesEvent)
            ->removeGestureRecognizerFromComponents(*this, {touch});
    }
    activeTouches_.erase(touch->identifier());
    node_->stopTrackingEvents({detail::GestureEventIdentifier::touch(touch->identifier())});
}

void GestureRecognizer::transferTouchesFromGestureRecognizer(
    const std::shared_ptr<GestureRecognizer> &source
) {
    if (!source) {
        return;
    }
    const auto lifetime = shared_from_this();
    const auto touchesEventForView =
        [](const std::shared_ptr<View> &owner) -> std::shared_ptr<detail::TouchesEvent> {
        const auto dispatcher = owner ? EventDispatcher::eventDispatcherForView(*owner) : nullptr;
        return dispatcher ? dispatcher->touchesEvent() : nullptr;
    };
    const auto event = touchesEventForView(view());
    if (event != touchesEventForView(source->view())) {
        throw std::logic_error("The recognizer to transfer touches from is not in the same window scene");
    }
    if (!event) {
        return;
    }
    std::vector<std::shared_ptr<Touch>> touches;
    for (const auto &[identifier, weak] : source->activeTouches_) {
        if (auto touch = weak.lock()) {
            touches.push_back(std::move(touch));
        }
    }
    for (const auto &touch : touches) {
        // Every touch of the shared touches event is in the receiver's window, the branch that removes the
        // touch from all its recognizers and moves it to the receiver's window is unreachable here.
        source->removeTouch(touch, *event);
        addTouch(touch, *event);
    }
}

detail::GestureEnvironment *GestureRecognizer::gestureEnvironmentForEvent(detail::TouchesEvent &event) {
    if (auto *environment = event.gestureEnvironment()) {
        environment->addGestureRecognizer(shared_from_this());
        return environment;
    }
    return nullptr;
}

void GestureRecognizer::addTouch(const std::shared_ptr<Touch> &touch, detail::TouchesEvent &event) {
    if (!supportsTouchContinuation()) {
        return;
    }
    if (const auto active = activeTouches_.find(touch->identifier());
        active != activeTouches_.end() && active->second.lock() == touch) {
        return;
    }
    const auto lifetime = shared_from_this();
    auto *environment = gestureEnvironmentForEvent(event);
    touch->addGestureRecognizer(lifetime);
    event.addTouch(touch, true);
    if (touch->phase() == TouchPhase::Ended || touch->phase() == TouchPhase::Cancelled || !environment) {
        return;
    }
    environment->scheduleTouchContinuationDeliveryForGestureRecognizer(
        lifetime,
        [touch, retained = std::static_pointer_cast<detail::TouchesEvent>(event.shared_from_this())](
            GestureRecognizer &recognizer
        ) {
            const auto phase = touch->phase_;
            touch->phase_ = TouchPhase::Began;
            recognizer.componentsBegan({touch}, *retained);
            recognizer.delivered_ = true;
            touch->phase_ = phase;
        }
    );
}

void GestureRecognizer::removeTouch(const std::shared_ptr<Touch> &touch, detail::TouchesEvent &event) {
    removeTouch(touch, event, false);
}

void GestureRecognizer::removeTouch(
    const std::shared_ptr<Touch> &touch, detail::TouchesEvent &event, bool byCancellingTouches
) {
    const auto active = activeTouches_.find(touch->identifier());
    if (active == activeTouches_.end() || active->second.lock() != touch || !gestureEnvironment_) {
        return;
    }
    gestureEnvironment_->scheduleTouchContinuationDeliveryForGestureRecognizer(
        shared_from_this(),
        [touch,
         retained = std::static_pointer_cast<detail::TouchesEvent>(event.shared_from_this()),
         byCancellingTouches](GestureRecognizer &recognizer) {
            recognizer.delivered_ = true;
            const auto phase = touch->phase_;
            if (byCancellingTouches) {
                touch->phase_ = TouchPhase::Cancelled;
                recognizer.componentsCancelled({touch}, *retained);
            } else {
                touch->phase_ = TouchPhase::Ended;
                recognizer.componentsEnded({touch}, *retained);
            }
            retained->removeTouchFromGestureRecognizer(*touch, recognizer);
            touch->removeGestureRecognizer(recognizer);
            touch->phase_ = phase;
        }
    );
}

void GestureRecognizer::delayActiveEventsToRespondersIfNeeded() {
    delayTouchesForEventIfNeeded(activeTouchesEvent_.lock());
}

void GestureRecognizer::delayTouchesForEventIfNeeded(const std::shared_ptr<detail::TouchesEvent> &event) {
    if (delaysPointersBegan_ || !delayedTouches_.empty()) {
        delayTouchesForEvent(event, TouchPhase::Began);
    }
    if (delaysPointersEnded_) {
        delayTouchesForEvent(event, TouchPhase::Ended);
    }
}

void GestureRecognizer::delayTouchesForEvent(
    const std::shared_ptr<detail::TouchesEvent> &event, TouchPhase phase
) {
    const auto dispatcher = delayedEventComponentDispatcher();
    if (!event || !dispatcher) {
        return;
    }
    for (const auto &touch : event->touchesForGesture(*this, phase)) {
        const bool delayed =
            std::any_of(delayedTouches_.begin(), delayedTouches_.end(), [&](const auto &delayedTouch) {
                return delayedTouch->touch == touch;
            });
        if (!delayed) {
            delayedTouches_.push_back(dispatcher->delayedTouchForTouch(touch, *event));
        }
    }
}

void GestureRecognizer::enqueueDelayedTouchesToSend() {
    if (delayedTouches_.empty()) {
        return;
    }
    const auto dispatcher = delayedEventComponentDispatcher();
    std::vector<std::shared_ptr<detail::GestureDelayedTouch>> enqueued;
    for (const auto &delayedTouch : delayedTouches_) {
        if (delayedTouch->touch->isDelayed() && delayedTouch->delayCount == 1) {
            if (dispatcher) {
                dispatcher->enqueueDelayedTouchToSend(delayedTouch);
            }
            enqueued.push_back(delayedTouch);
        }
    }
    std::erase_if(delayedTouches_, [&](const auto &delayedTouch) {
        return std::find(enqueued.begin(), enqueued.end(), delayedTouch) != enqueued.end();
    });
    clearDelayedTouches();
}

void GestureRecognizer::clearDelayedTouches() {
    const auto delayedTouches = std::exchange(delayedTouches_, {});
    if (const auto dispatcher = delayedEventComponentDispatcher()) {
        for (const auto &delayedTouch : delayedTouches) {
            dispatcher->removeDelayedTouch(delayedTouch);
        }
    }
}

void GestureRecognizer::touchWasCancelled(const Touch &touch) {
    const auto it =
        std::find_if(delayedTouches_.begin(), delayedTouches_.end(), [&](const auto &delayedTouch) {
            return delayedTouch->touch.get() == &touch;
        });
    if (it == delayedTouches_.end()) {
        return;
    }
    const auto delayedTouch = *it;
    delayedTouches_.erase(it);
    if (const auto dispatcher = delayedEventComponentDispatcher()) {
        dispatcher->removeDelayedTouch(delayedTouch);
    }
}

// Resets the recognizer, leaves all active events, clears cached input flags, and releases delayed touches.
void GestureRecognizer::resetGestureRecognizer() {
    reset();
    if (gestureEnvironment_) {
        gestureEnvironment_->removeGestureRecognizerFromEvents(*this);
    }
    activeTouches_.clear();
    activeTouchesEvent_.reset();
    activeHoverEvent_.reset();
    activeScrollEvent_.reset();
    activeTransformEvent_.reset();
    buttonMask_ = EventButtonMask::None;
    modifierFlags_ = KeyModifierFlags::None;
    delivered_ = false;
    actionSent_ = false;
    terminalActionSent_ = false;
    willBeginAfterSatisfyingFailureRequirements_ = false;
    enqueueDelayedTouchesToSend();
}

void GestureRecognizer::updateCachedActiveEventProperties() {
    buttonMask_ = EventButtonMask::None;
    modifierFlags_ = KeyModifierFlags::None;
    if (const auto event = activeTouchesEvent_.lock()) {
        buttonMask_ = buttonMask_ | event->buttonMask();
        modifierFlags_ = modifierFlags_ | event->modifierFlags();
    }
    if (const auto event = activeHoverEvent_.lock()) {
        buttonMask_ = buttonMask_ | event->buttonMask();
        modifierFlags_ = modifierFlags_ | event->modifierFlags();
    }
    if (const auto event = activeScrollEvent_.lock()) {
        buttonMask_ = buttonMask_ | event->buttonMask();
        modifierFlags_ = modifierFlags_ | event->modifierFlags();
    }
    if (const auto event = activeTransformEvent_.lock()) {
        buttonMask_ = buttonMask_ | event->buttonMask();
        modifierFlags_ = modifierFlags_ | event->modifierFlags();
    }
}

void GestureRecognizer::addActiveTouches(
    const Touches &touches, const Event &event, uint64_t eventIdentifier
) {
    std::set<detail::GestureEventIdentifier> tracked{detail::GestureEventIdentifier::event(eventIdentifier)};
    for (const auto &touch : touches) {
        activeTouches_[touch->identifier()] = touch;
        tracked.insert(detail::GestureEventIdentifier::touch(touch->identifier()));
    }
    node_->startTrackingEvents(tracked);
}

void GestureRecognizer::componentsBegan(const Touches &touches, const Event &event) {
    if (event.type() == EventType::Hover) {
        const auto &hover = static_cast<const detail::HoverEvent &>(event);
        activeHoverEvent_ = std::const_pointer_cast<detail::HoverEvent>(hover.shared_from_this());
        updateCachedActiveEventProperties();
        if (!conformsToHoverEventRespondable()) {
            return;
        }
        addActiveTouches(touches, event, hover.identifier());
        hoverEntered(touches, event);
        return;
    }
    const auto &touchesEvent = static_cast<const detail::TouchesEvent &>(event);
    activeTouchesEvent_ = std::const_pointer_cast<detail::TouchesEvent>(touchesEvent.shared_from_this());
    updateCachedActiveEventProperties();
    addActiveTouches(touches, event, touchesEvent.identifier());
    touchesBegan(touches, event);
}

void GestureRecognizer::componentsChanged(const Touches &touches, const Event &event) {
    if (event.type() == EventType::Scroll) {
        const auto &scroll = static_cast<const detail::ScrollEvent &>(event);
        activeScrollEvent_ = std::const_pointer_cast<detail::ScrollEvent>(scroll.shared_from_this());
        node_->startTrackingEvents({detail::GestureEventIdentifier::event(scroll.identifier())});
        updateCachedActiveEventProperties();
        if (conformsToScrollEventRespondable()) {
            scrollingChangedWithEvent(scroll);
        }
        return;
    }
    if (event.type() == EventType::Transform) {
        const auto &transform = static_cast<const detail::TransformEvent &>(event);
        activeTransformEvent_ = std::const_pointer_cast<detail::TransformEvent>(transform.shared_from_this());
        node_->startTrackingEvents({detail::GestureEventIdentifier::event(transform.identifier())});
        updateCachedActiveEventProperties();
        transformChangedWithEvent(transform);
        return;
    }
    if (event.type() == EventType::Hover) {
        updateCachedActiveEventProperties();
        if (conformsToHoverEventRespondable()) {
            hoverMoved(touches, event);
        }
        return;
    }
    const auto &touchesEvent = static_cast<const detail::TouchesEvent &>(event);
    activeTouchesEvent_ = std::const_pointer_cast<detail::TouchesEvent>(touchesEvent.shared_from_this());
    updateCachedActiveEventProperties();
    node_->startTrackingEvents({detail::GestureEventIdentifier::event(touchesEvent.identifier())});
    touchesMoved(touches, event);
}

void GestureRecognizer::componentsEnded(const Touches &touches, const Event &event) {
    updateCachedActiveEventProperties();
    if (event.type() == EventType::Hover) {
        if (conformsToHoverEventRespondable()) {
            hoverExited(touches, event);
            for (const auto &touch : touches) {
                activeTouches_.erase(touch->identifier());
            }
        }
        return;
    }
    for (const auto &touch : touches) {
        activeTouches_.erase(touch->identifier());
    }
    touchesEnded(touches, event);
}

void GestureRecognizer::componentsCancelled(const Touches &touches, const Event &event) {
    updateCachedActiveEventProperties();
    if (event.type() == EventType::Hover) {
        if (conformsToHoverEventRespondable()) {
            hoverCancelled(touches, event);
            for (const auto &touch : touches) {
                activeTouches_.erase(touch->identifier());
            }
        }
        return;
    }
    for (const auto &touch : touches) {
        activeTouches_.erase(touch->identifier());
    }
    touchesCancelled(touches, event);
}

// NO when the delegate's canPrevent answer is NO or when the delegate allows simultaneous recognition.
// UiUi's setSimultaneousRecognition callback is a delegate answer.
bool GestureRecognizer::delegateCanPrevent(const std::shared_ptr<GestureRecognizer> &other) const {
    if (const auto receiver = delegate()) {
        if (!receiver->canPrevent(*this, *other) || receiver->shouldRecognizeSimultaneously(*this, *other)) {
            return false;
        }
    }
    return !(simultaneous_ && simultaneous_(other));
}

bool GestureRecognizer::delegateCanBePreventedBy(const std::shared_ptr<GestureRecognizer> &other) const {
    if (const auto receiver = delegate()) {
        if (!receiver->canBePreventedBy(*this, *other) ||
            receiver->shouldRecognizeSimultaneously(*this, *other)) {
            return false;
        }
    }
    return !(simultaneous_ && simultaneous_(other));
}

bool GestureRecognizer::delegateCanCancel(const std::shared_ptr<GestureRecognizer> &other) const {
    const auto receiver = delegate();
    return !receiver || receiver->canCancel(*this, *other);
}

bool GestureRecognizer::delegateCanBeCancelledBy(const std::shared_ptr<GestureRecognizer> &other) const {
    const auto receiver = delegate();
    return receiver && receiver->canBeCancelledBy(*this, *other);
}

std::vector<std::shared_ptr<View>> GestureRecognizer::gatherViewsToQueryForDelegateCall() const {
    std::vector<std::shared_ptr<View>> views;
    if (!cancelsPointersInView_) {
        return views;
    }
    for (const auto &touch : activeEventTouches()) {
        auto touchView = touch->view();
        if (touchView && std::find(views.begin(), views.end(), touchView) == views.end()) {
            views.push_back(std::move(touchView));
        }
    }
    return views;
}

// The touched views may veto recognition before the delegate is asked; a delegate that is itself one of
// those views is not asked twice.
bool GestureRecognizer::shouldBegin() {
    const auto views = gatherViewsToQueryForDelegateCall();
    for (const auto &touchView : views) {
        if (!touchView->gestureRecognizerShouldBegin(*this)) {
            return false;
        }
    }
    if (shouldBegin_ && !shouldBegin_()) {
        return false;
    }
    const auto receiver = delegate();
    if (!receiver) {
        return true;
    }
    const auto *delegateView = dynamic_cast<const View *>(receiver.get());
    const bool queried = delegateView && std::any_of(views.begin(), views.end(), [&](const auto &touchView) {
                             return touchView.get() == delegateView;
                         });
    return queried || receiver->gestureRecognizerShouldBegin(*this);
}

// The subclass's -shouldRequireFailureOfGestureRecognizer:, then the delegate's public and private
// -gestureRecognizer:shouldRequireFailureOfGestureRecognizer:. UiUi recognizers answer through their
// delegate; UIKit's _acceptsBeingFailureRequirementForGestureRecognizer: and
// _acceptsBeingFailureDependentOnGestureRecognizer: checks accept every pair UiUi forms.
bool GestureRecognizer::needsDynamicFailureRequirementForGestureRecognizer(const GestureRecognizer &other) {
    const auto receiver = delegate();
    return receiver && receiver->shouldRequireFailureOf(*this, other);
}

// The mirror of the failure requirement, through
// -gestureRecognizer:shouldBeRequiredToFailByGestureRecognizer:.
bool GestureRecognizer::needsDynamicDependentRequirementForGestureRecognizer(const GestureRecognizer &other) {
    const auto receiver = delegate();
    return receiver && receiver->shouldBeRequiredToFailBy(*this, other);
}

bool GestureRecognizer::canPrevent(const std::shared_ptr<GestureRecognizer> &) const {
    return true;
}

bool GestureRecognizer::canBePreventedBy(const std::shared_ptr<GestureRecognizer> &) const {
    return true;
}

bool GestureRecognizer::canCancel(const std::shared_ptr<GestureRecognizer> &) const {
    return true;
}

bool GestureRecognizer::canBeCancelledBy(const std::shared_ptr<GestureRecognizer> &) const {
    return false;
}

bool GestureRecognizer::acceptsPointer(const PointerEvent &event) const {
    return event.kind != PointerKind::IndirectPointer || event.buttons == 0 ||
           (event.buttons & static_cast<uint32_t>(defaultAllowedMouseButtons())) != 0;
}

void GestureRecognizer::advanceTime(double) {}

void GestureRecognizer::reset() {}

} // namespace uiui

void uiui::GestureRecognizer::pointerEvent(const PointerEvent &) {}

void uiui::GestureRecognizer::touchesBegan(const Touches &touches, const Event &) {
    for (const auto &touch : touches) {
        pointerEvent(touch->pointerEvent());
    }
}

void uiui::GestureRecognizer::touchesMoved(const Touches &touches, const Event &) {
    for (const auto &touch : touches) {
        pointerEvent(touch->pointerEvent());
    }
}

void uiui::GestureRecognizer::touchesEnded(const Touches &touches, const Event &) {
    for (const auto &touch : touches) {
        pointerEvent(touch->pointerEvent());
    }
}

void uiui::GestureRecognizer::touchesCancelled(const Touches &touches, const Event &) {
    for (const auto &touch : touches) {
        pointerEvent(touch->pointerEvent());
    }
}
