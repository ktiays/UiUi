//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/PointerEvent.h"
#include "UiUi/Events/Event.h"
#include "UiUi/Events/InputEvents.h"
#include "UiUi/Gestures/Internal/GestureNode/GestureNode.h"
#include <array>
#include <cstring>
#include <functional>
#include <memory>
#include <map>
#include <optional>
#include <string>
#include <type_traits>
#include <typeindex>
#include <vector>

namespace uiui {

class View;

namespace detail {
class GestureEnvironment;
class TouchesEvent;
class HoverEvent;
class HoverTouchDeliveryTable;
class ScrollEvent;
class TransformEvent;
class GestureDelayedEventComponentDispatcher;
struct GestureDelayedTouch;
} // namespace detail
enum class GestureState { Possible, Began, Changed, Ended, Cancelled, Failed, Recognized = Ended };

enum class GestureType {
    Tap,
    LongPress,
    ScrollViewKnobLongPress,
    Pan,
    ScrollViewPan,
    Swipe,
    ParallaxTransitionPan,
    Pinch,
    Rotation,
    SwipeActionPan,
};

class GestureRecognizer;

// The action of a target-action pair: a member function of the target's class that takes the recognizer
// (or a recognizer class the recognizer belongs to) or nothing. It stands for UIKit's selector; two actions
// are equal when they name the same member function.
class GestureRecognizerAction {
    public:
    template <class Class, class Recognizer>
        requires std::is_base_of_v<GestureRecognizer, Recognizer>
    GestureRecognizerAction(void (Class::*action)(Recognizer &)) : type_(typeid(action)) { // NOLINT
        store(action);
        perform_ = [](const unsigned char *bytes, void *target, GestureRecognizer &recognizer) {
            void (Class::*member)(Recognizer &);
            std::memcpy(&member, bytes, sizeof(member));
            (static_cast<Class *>(target)->*member)(static_cast<Recognizer &>(recognizer));
        };
        accepts_ = [](GestureRecognizer &recognizer) {
            return dynamic_cast<Recognizer *>(&recognizer) != nullptr;
        };
    }

    template <class Class>
    GestureRecognizerAction(void (Class::*action)()) : type_(typeid(action)) { // NOLINT
        store(action);
        perform_ = [](const unsigned char *bytes, void *target, GestureRecognizer &) {
            void (Class::*member)();
            std::memcpy(&member, bytes, sizeof(member));
            (static_cast<Class *>(target)->*member)();
        };
        accepts_ = [](GestureRecognizer &) { return true; };
    }

    bool operator==(const GestureRecognizerAction &other) const {
        return type_ == other.type_ && bytes_ == other.bytes_;
    }

    private:
    friend class GestureRecognizer;

    template <class Member> void store(Member member) {
        static_assert(sizeof(Member) <= sizeof(bytes_), "A member function pointer must fit an action");
        std::memcpy(bytes_.data(), &member, sizeof(member));
    }

    std::type_index type_;
    std::array<unsigned char, 2 * sizeof(void *)> bytes_{};
    void (*perform_)(const unsigned char *, void *, GestureRecognizer &) = nullptr;
    bool (*accepts_)(GestureRecognizer &) = nullptr;
};

class GestureRecognizerDelegate {
    public:
    virtual ~GestureRecognizerDelegate() = default;

    virtual bool gestureRecognizerShouldBegin(const GestureRecognizer &) {
        return true;
    }

    virtual bool shouldReceiveEvent(const GestureRecognizer &, const Event &) {
        return true;
    }

    virtual bool shouldReceiveTouch(const GestureRecognizer &, const Touch &) {
        return true;
    }

    virtual bool shouldRecognizeSimultaneously(const GestureRecognizer &, const GestureRecognizer &) {
        return false;
    }

    virtual bool shouldRequireFailureOf(const GestureRecognizer &, const GestureRecognizer &) {
        return false;
    }

    virtual bool shouldBeRequiredToFailBy(const GestureRecognizer &, const GestureRecognizer &) {
        return false;
    }

    virtual bool canPrevent(const GestureRecognizer &, const GestureRecognizer &) {
        return true;
    }

    // -gestureRecognizer:canBePreventedByGestureRecognizer:, read by
    // _delegateCanBePreventedByGestureRecognizer:. Default YES.
    virtual bool canBePreventedBy(const GestureRecognizer &, const GestureRecognizer &) {
        return true;
    }

    // -_gestureRecognizer:canCancelGestureRecognizer:, read by _delegateCanCancelGestureRecognizer:.
    // Default YES.
    virtual bool canCancel(const GestureRecognizer &, const GestureRecognizer &) {
        return true;
    }

    // -_gestureRecognizer:canBeCancelledByGestureRecognizer:, read by
    // _delegateCanBeCancelledByGestureRecognizer:. Default NO.
    virtual bool canBeCancelledBy(const GestureRecognizer &, const GestureRecognizer &) {
        return false;
    }
};

// A recognizer owns its gesture node, is that node's delegate, and while it has a view acts as its
// container. Its state is derived from the node.
class GestureRecognizer : public std::enable_shared_from_this<GestureRecognizer>,
                          public detail::GestureNodeDelegate,
                          public detail::GestureNodeContainer {
    public:
    void setDelegate(std::shared_ptr<GestureRecognizerDelegate> delegate) {
        delegate_ = delegate;
    }

    std::shared_ptr<GestureRecognizerDelegate> delegate() const {
        return delegate_.lock();
    }

    bool cancelsTouchesInView() const {
        return cancelsPointersInView();
    }

    void setCancelsTouchesInView(bool value) {
        setCancelsPointersInView(value);
    }

    bool delaysTouchesBegan() const {
        return delaysPointersBegan();
    }

    void setDelaysTouchesBegan(bool value) {
        setDelaysPointersBegan(value);
    }

    bool delaysTouchesEnded() const {
        return delaysPointersEnded();
    }

    void setDelaysTouchesEnded(bool value) {
        setDelaysPointersEnded(value);
    }

    GestureRecognizer(const GestureRecognizer &) = delete;

    GestureRecognizer &operator=(const GestureRecognizer &) = delete;

    ~GestureRecognizer() override;

    GestureState state() const;

    std::shared_ptr<View> view() const {
        return view_.lock();
    }

    bool isEnabled() const {
        return !node_->isDisabled();
    }

    // Toggles the node's disabled option, which fails the node at once with a terminated reason.
    void setEnabled(bool value);

    // The count of the recognizer's touches in its active touches event, Stationary touches and touches
    // that ended in the current frame included.
    size_t numberOfTouches() const;

    // Over the recognizer's touches in its active touches event, each touch's location in `view` is added
    // to a running sum truncated to an integer after each addition, and the sums are divided by the count
    // with integer division. Without touches it is the zero point. A null view means root (window)
    // coordinates; nullopt reports a failed coordinate conversion.
    virtual std::optional<ipr::Point> locationInView(const std::shared_ptr<View> &view = nullptr) const;

    // The touches sorted by path index, unrounded. An index beyond the count throws std::out_of_range, as
    // UIKit raises.
    std::optional<ipr::Point>
    locationOfTouchInView(size_t index, const std::shared_ptr<View> &view = nullptr) const;

    // The recognizer releases its delay of the touch (the touch reaches its view once no other recognizer
    // delays it), and the touch's later phases are no longer sent to the recognizer. `event` is the
    // touches event the recognizer received the touch in.
    void ignoreTouch(const std::shared_ptr<Touch> &touch, const Event &event);

    // Every touch `source` is tracking moves to the receiver. Nothing is delivered at once: `source` is
    // scheduled a touchesEnded (not touchesCancelled) that detaches the touch from it, and the receiver,
    // when its class supports touch continuation and it does not hold the touch yet, is scheduled a
    // touchesBegan with the touch's phase set to Began. Both run when the gesture environment runs its
    // touch continuation actions; the receiver then receives the touch's later phases from regular
    // delivery. Both recognizers must be in the same touches event, as UIKit asserts ("is not in the same
    // window scene"); UiUi has one touches event per window, so recognizers in different windows throw
    // std::logic_error, and UIKit's branch that moves a touch to the receiver's window is unreachable and
    // not built.
    void transferTouchesFromGestureRecognizer(const std::shared_ptr<GestureRecognizer> &source);

    bool isActive() const;

    // YES. A class that answers NO is never collected for a continued touch and never receives one by
    // transfer. Departure: C++ has no class methods, so it is a virtual member each class answers.
    virtual bool supportsTouchContinuation() const {
        return true;
    }

    // A recognizer that keeps its touches is not cancelled when touch continuation moves them to another
    // view. NO by default.
    bool keepTouchesOnContinuation() const {
        return keepTouchesOnContinuation_;
    }

    void setKeepTouchesOnContinuation(bool keeps) {
        keepTouchesOnContinuation_ = keeps;
    }

    // The target-action pair (UIGestureRecognizerTarget) joins the end of the recognizer's targets unless
    // the same action is already registered for the same target. The recognizer holds the target weakly
    // (objc_storeWeak), so a destroyed target receives nothing; a null target adds nothing, as a nil
    // target does in UIKit. An action whose argument is a recognizer class this recognizer does not belong
    // to throws std::invalid_argument. -initWithTarget:action: is init followed by this call; UiUi
    // recognizers have no such constructor.
    template <class Target, class Class, class Recognizer>
        requires std::is_base_of_v<Class, Target>
    void addTarget(const std::shared_ptr<Target> &target, void (Class::*action)(Recognizer &)) {
        addTargetAction(
            std::static_pointer_cast<Class>(target),
            objectIdentity(target.get()),
            GestureRecognizerAction(action)
        );
    }

    template <class Target, class Class>
        requires std::is_base_of_v<Class, Target>
    void addTarget(const std::shared_ptr<Target> &target, void (Class::*action)()) {
        addTargetAction(
            std::static_pointer_cast<Class>(target),
            objectIdentity(target.get()),
            GestureRecognizerAction(action)
        );
    }

    // Every pair whose target is `target` (any target for null) and whose action is `action` (any action
    // when empty) leaves the targets. A pair whose target was destroyed matches every target, as a pair
    // whose weak target loads nil does in UIKit.
    template <class Target>
    void removeTarget(
        const std::shared_ptr<Target> &target,
        const std::optional<GestureRecognizerAction> &action = std::nullopt
    ) {
        removeTargetAction(target, target ? objectIdentity(target.get()) : nullptr, action);
    }

    void removeTarget(std::nullptr_t, const std::optional<GestureRecognizerAction> &action = std::nullopt) {
        removeTargetAction(nullptr, nullptr, action);
    }

    void setShouldBegin(std::function<bool()> callback) {
        shouldBegin_ = std::move(callback);
    }

    void setShouldReceive(std::function<bool(const PointerEvent &)> callback) {
        shouldReceive_ = std::move(callback);
    }

    void setSimultaneousRecognition(std::function<bool(std::shared_ptr<GestureRecognizer>)> callback) {
        simultaneous_ = std::move(callback);
    }

    // Adds a regular outgoing failure relation to `other`'s node. A self-requirement is ignored; cycles
    // are not checked.
    void requireFailureOf(const std::shared_ptr<GestureRecognizer> &other);

    void removeFailureRequirement(const std::shared_ptr<GestureRecognizer> &other);

    // On the Gestures framework path, the node's tag. UiUi's empty string stands for nil.
    const std::string &name() const {
        return node_->tag();
    }

    void setName(std::string name) {
        node_->setTag(std::move(name));
    }

    // The buttons of the recognizer's active events, cached when it receives touches
    // (updateCachedActiveEventProperties).
    EventButtonMask buttonMask() const {
        return buttonMask_;
    }

    // The modifier keys of the recognizer's active events, cached with the buttons.
    KeyModifierFlags modifierFlags() const {
        return modifierFlags_;
    }

    bool canExcludeWithActiveRequirements() const {
        return !node_->disallowsExclusionWithUnresolvedFailureRequirements();
    }

    void setCanExcludeWithActiveRequirements(bool value) {
        node_->setDisallowsExclusionWithUnresolvedFailureRequirements(!value);
    }

    // The node's isGloballyScoped option, which lifts the same-branch rule of its relations.
    bool globallyScoped() const {
        return node_->isGloballyScoped();
    }

    void setGloballyScoped(bool value) {
        node_->setGloballyScoped(value);
    }

    // The node has a blocking failure requirement.
    bool hasUnmetFailureRequirements() const;

    // The view the recognizer is attached to.
    std::shared_ptr<View> container() const {
        return view();
    }

    int depthFirstCompare(const GestureRecognizer &other) const;

    const std::shared_ptr<detail::GestureNode> &node() const {
        return node_;
    }

    bool cancelsPointersInView() const {
        return cancelsPointersInView_;
    }

    void setCancelsPointersInView(bool value) {
        cancelsPointersInView_ = value;
    }

    bool delaysPointersBegan() const {
        return delaysPointersBegan_;
    }

    void setDelaysPointersBegan(bool value) {
        delaysPointersBegan_ = value;
    }

    bool delaysPointersEnded() const {
        return delaysPointersEnded_;
    }

    void setDelaysPointersEnded(bool value) {
        delaysPointersEnded_ = value;
    }

    virtual bool canPrevent(const std::shared_ptr<GestureRecognizer> &other) const;

    virtual bool canBePreventedBy(const std::shared_ptr<GestureRecognizer> &other) const;

    virtual bool canCancel(const std::shared_ptr<GestureRecognizer> &other) const;

    virtual bool canBeCancelledBy(const std::shared_ptr<GestureRecognizer> &other) const;

    void setAllowedPointerKinds(std::vector<PointerKind> kinds) {
        allowedPointerKinds_ = std::move(kinds);
    }

    const std::vector<PointerKind> &allowedPointerKinds() const {
        return allowedPointerKinds_;
    }

    void setRequiresExclusivePointerKind(bool exclusive) {
        exclusivePointerKind_ = exclusive;
    }

    bool requiresExclusivePointerKind() const {
        return exclusivePointerKind_;
    }

    virtual bool shouldReceiveEvent(const Event &event) const {
        switch (event.type()) {
            case EventType::Hover:
                return conformsToHoverEventRespondable() || driverShouldReceiveEvent(event);
            case EventType::Scroll:
                return conformsToScrollEventRespondable() || driverShouldReceiveEvent(event);
            case EventType::Transform:
                return conformsToTransformEventRespondable() || driverShouldReceiveEvent(event);
            case EventType::Touches:
                return true;
        }
        return true;
    }

    // the class receives scroll events through
    // _scrollingChangedWithEvent:.
    virtual bool conformsToScrollEventRespondable() const {
        return false;
    }

    // the class receives transform events through
    // _transformChangedWithEvent:.
    virtual bool conformsToTransformEventRespondable() const {
        return false;
    }

    virtual bool driverShouldReceiveEvent(const Event &) const {
        return false;
    }

    // YES. Asked by _shouldReceiveTouch:forEvent:recognizerView: after _shouldReceiveEvent: and the
    // delegate's shouldReceiveEvent:.
    virtual bool shouldReceiveTouch(const Touch &, const Event &) const {
        return true;
    }

    // the class receives hover events through
    // _hoverEntered:withEvent:, _hoverMoved:withEvent:, _hoverExited:withEvent: and
    // _hoverCancelled:withEvent:. UIKit derives it from the class's protocol conformance; C++ answers it
    // per class.
    virtual bool conformsToHoverEventRespondable() const {
        return false;
    }

    // NO. While the pointer is locked a hover delivery table takes only recognizers that answer YES.
    virtual bool wantsHoverEventsWhilePointerIsLocked() const {
        return false;
    }

    // NO. A paused recognizer sends no action while it is Possible, Began or Changed.
    virtual bool isPaused() const {
        return false;
    }

    virtual EventButtonMask defaultAllowedMouseButtons() const {
        return EventButtonMask::Primary;
    }

    // A plain recognizer is no known kind.
    virtual bool isGestureType(GestureType) const {
        return false;
    }

    virtual bool needsDynamicFailureRequirementForGestureRecognizer(const GestureRecognizer &other);

    // Whether `other` must wait for this recognizer to fail.
    virtual bool needsDynamicDependentRequirementForGestureRecognizer(const GestureRecognizer &other);

    virtual bool acceptsPointer(const PointerEvent &event) const;

    protected:
    GestureRecognizer();

    // Began or Changed.
    bool isRecognizing() const;

    // the recognizer received an event since its last reset.
    bool isDelivered() const {
        return delivered_;
    }

    // The touches the recognizer received and that have not ended, in the order of their identifiers.
    Touches activeTouches() const;

    // The recognizer's active event of the given type, or null.
    std::shared_ptr<const Event> activeEventOfType(EventType type) const;

    // The touches event the recognizer received touches of (_addActiveEvent:), until it leaves its events
    // at reset.
    std::shared_ptr<const Event> activeTouchesEvent() const;

    // _activeTouchesEvent is not nil.
    bool hasActiveTouchesEvent() const {
        return activeTouchesEvent() != nullptr;
    }

    void setState(GestureState state);

    virtual void touchesBegan(const Touches &touches, const Event &event);

    virtual void touchesMoved(const Touches &touches, const Event &event);

    virtual void touchesEnded(const Touches &touches, const Event &event);

    virtual void touchesCancelled(const Touches &touches, const Event &event);

    virtual void pointerEvent(const PointerEvent &event);

    // The hover event's deliveries to a recognizer that conforms to hover event delivery: the pointer
    // reached its view (-_hoverEntered:withEvent:), moved over it (-_hoverMoved:withEvent:), left it
    // (-_hoverExited:withEvent:), or the delivery was cancelled (-_hoverCancelled:withEvent:). `touches`
    // holds the hover touches; `event` is the hover event.
    virtual void hoverEntered(const Touches &touches, const Event &event) {}

    virtual void hoverMoved(const Touches &touches, const Event &event) {}

    virtual void hoverExited(const Touches &touches, const Event &event) {}

    virtual void hoverCancelled(const Touches &touches, const Event &event) {}

    // The scroll event's delivery to a recognizer that conforms to scroll event delivery.
    virtual void scrollingChangedWithEvent(const detail::ScrollEvent &event) {}

    // The transform event's delivery: the driver's transformChangedWithEvent: for a recognizer with a
    // driver, then _transformChangedWithEvent: for one that conforms to transform event delivery. UiUi has
    // one hook for both.
    virtual void transformChangedWithEvent(const detail::TransformEvent &event) {}

    virtual void advanceTime(double timestamp);

    // Whether the recognizer's state advances with time through advanceTime (a tap's or a long press's
    // delays): while attached it keeps its host's display updates coming (WindowScene::hasPendingUpdates). A
    // recognizer that changes only on events lets a host pause while it is attached; work it leaves outside
    // an event reaches the host through the coordinator's update request. UiUi design: UIKit's recognizers
    // schedule their delays on the run loop.
    virtual bool advancesWithTime() const {
        return false;
    }

    // Called only when recognition was held pending a failure requirement.
    virtual void willBeginAfterSatisfyingFailureRequirements() {}

    virtual void reset();

    private:
    friend class View;
    friend class detail::GestureEnvironment;
    friend class detail::TouchesEvent;
    friend class detail::HoverEvent;
    friend class detail::HoverTouchDeliveryTable;
    friend class detail::ScrollEvent;
    friend class detail::TransformEvent;
    friend class detail::GestureDelayedEventComponentDispatcher;

    // Unless the class does not support touch continuation or the recognizer already tracks the touch, the
    // touch carries the recognizer, joins the event for delayed delivery
    // (_addTouch:forDelayedDelivery:YES) and, when it is neither Ended nor Cancelled, the recognizer is
    // scheduled a delivery that sets the touch's phase to Began, calls _componentsBegan:withEvent: with
    // the touch alone, marks the recognizer delivered and restores the phase.
    void addTouch(const std::shared_ptr<Touch> &touch, detail::TouchesEvent &event);

    // RemoveTouch without cancelling.
    void removeTouch(const std::shared_ptr<Touch> &touch, detail::TouchesEvent &event);

    // When the recognizer tracks the touch, it is scheduled a delivery that marks it delivered, sets the
    // touch's phase to Cancelled (touchesCancelled) or Ended (touchesEnded), calls the matching component
    // method with the touch alone, detaches the touch from the recognizer and restores the phase.
    void
    removeTouch(const std::shared_ptr<Touch> &touch, detail::TouchesEvent &event, bool byCancellingTouches);

    // The gesture environment that schedules this recognizer's touch continuation deliveries.
    detail::GestureEnvironment *gestureEnvironmentForEvent(detail::TouchesEvent &event);

    // _addActiveEvent: and _updateCachedActiveEventProperties, then by the event's type: for touches
    // _addActiveTouches:forEvent:, which tracks the event and the touches on the node, and touchesBegan;
    // for a hover event, when the recognizer conforms to hover event delivery, _addActiveTouches:forEvent:
    // and _hoverEntered:withEvent:.
    void componentsBegan(const Touches &touches, const Event &event);

    // _addActiveEvent: for a scroll or transform event (UiUi also for touches),
    // _updateCachedActiveEventProperties, then by the event's type: touchesMoved; _hoverMoved:withEvent:
    // for a hover event when the recognizer conforms to hover event delivery; _scrollingChangedWithEvent:
    // for a scroll event when it conforms to scroll event delivery; transformChangedWithEvent for a
    // transform event.
    void componentsChanged(const Touches &touches, const Event &event);

    // _updateCachedActiveEventProperties, then for touches the touches leave the active touches before
    // touchesEnded; for a hover event _hoverExited:withEvent: runs before they leave.
    void componentsEnded(const Touches &touches, const Event &event);

    // As componentsEnded, with touchesCancelled and _hoverCancelled:withEvent:.
    void componentsCancelled(const Touches &touches, const Event &event);

    // The touches join the active touches and the node tracks them with the event.
    void addActiveTouches(const Touches &touches, const Event &event, uint64_t eventIdentifier);

    // The recognizer's touches in its active touches event.
    Touches activeEventTouches() const;

    void updateCachedActiveEventProperties();

    std::optional<detail::GestureRelationRole> gestureNode(
        detail::GestureNode &node,
        detail::GestureNodeRelationType relationType,
        detail::GestureNode &relatedNode
    ) override;

    bool gestureNodeShouldActivate(detail::GestureNode &node) override;

    void gestureNodeWillUnblock(detail::GestureNode &node) override;

    void gestureNode(detail::GestureNode &node, const detail::GesturePhase &phase) override;

    size_t indexOfGestureNode(const detail::GestureNode &node) const override;

    bool isDescendantOfContainer(
        const detail::GestureNodeContainer &container, const detail::GestureNode &referenceNode
    ) const override;

    bool isDeeperThanContainer(
        const detail::GestureNodeContainer &container, const detail::GestureNode &referenceNode
    ) const override;

    // The node's container is the recognizer while it has a view, nil otherwise.
    void updateContainer();

    void updateGestureForActiveEvents();

    void resetGestureRecognizer();

    void sendActions();

    template <class Object> static const void *objectIdentity(const Object *object) {
        if constexpr (std::is_polymorphic_v<Object>) {
            return dynamic_cast<const void *>(object);
        } else {
            return object;
        }
    }

    struct Target {
        std::weak_ptr<void> target;
        // The target object's identity (objectIdentity); together with the owner it decides whether two
        // targets are the same object.
        const void *object = nullptr;
        GestureRecognizerAction action;
    };

    void removeTargetAction(
        const std::shared_ptr<void> &target,
        const void *object,
        const std::optional<GestureRecognizerAction> &action
    );

    void addTargetAction(
        const std::shared_ptr<void> &target, const void *object, const GestureRecognizerAction &action
    );

    void sendTargetActions();

    void sendActionWithGestureRecognizer(const Target &target);

    void ignoreActiveEvents();

    // The touches of the active touches event (presses have no UiUi counterpart).
    void delayActiveEventsToRespondersIfNeeded();

    // Began touches when the recognizer delays touches began or already delays a touch; Ended touches when
    // it delays touches ended.
    void delayTouchesForEventIfNeeded(const std::shared_ptr<detail::TouchesEvent> &event);

    // Each of the recognizer's touches in `phase` that it does not delay yet gets its delayed touch from
    // the dispatcher.
    void delayTouchesForEvent(const std::shared_ptr<detail::TouchesEvent> &event, TouchPhase phase);

    // The delayed touches this recognizer is the last to delay are queued to send; the others only lose
    // this recognizer's delay.
    void enqueueDelayedTouchesToSend();

    // Every delay is dropped without sending (removeDelayedTouch:).
    void clearDelayedTouches();

    void touchWasCancelled(const Touch &touch);

    std::shared_ptr<detail::GestureDelayedEventComponentDispatcher> delayedEventComponentDispatcher() const {
        return delayedEventComponentDispatcher_.lock();
    }

    bool delegateCanPrevent(const std::shared_ptr<GestureRecognizer> &other) const;

    bool delegateCanBePreventedBy(const std::shared_ptr<GestureRecognizer> &other) const;

    bool delegateCanCancel(const std::shared_ptr<GestureRecognizer> &other) const;

    bool delegateCanBeCancelledBy(const std::shared_ptr<GestureRecognizer> &other) const;

    // The recognizer that is the node's delegate.
    static std::shared_ptr<GestureRecognizer> gestureRecognizerForNode(const detail::GestureNode &node);

    bool shouldBegin();

    std::vector<std::shared_ptr<View>> gatherViewsToQueryForDelegateCall() const;

    // The touches the recognizer received and that have not ended (UIKit's active touches, maintained by
    // _addActiveTouches:forEvent: and the ended and cancelled component calls).
    std::map<uint64_t, std::weak_ptr<Touch>> activeTouches_;
    // _activeTouchesEvent: the touches event among the recognizer's active events, set when it receives
    // touches and cleared when it leaves its events.
    std::weak_ptr<detail::TouchesEvent> activeTouchesEvent_;
    // The hover event among the recognizer's active events (_activeEvents): it joins them when its
    // components begin and leaves them when the recognizer resets.
    std::weak_ptr<detail::HoverEvent> activeHoverEvent_;
    // The scroll and transform events among the active events, from their first delivery
    // (_componentsChanged:withEvent:) until the recognizer resets or ignores its active events.
    std::weak_ptr<detail::ScrollEvent> activeScrollEvent_;
    std::weak_ptr<detail::TransformEvent> activeTransformEvent_;
    std::vector<std::shared_ptr<detail::GestureDelayedTouch>> delayedTouches_;
    std::weak_ptr<detail::GestureDelayedEventComponentDispatcher> delayedEventComponentDispatcher_;
    std::weak_ptr<GestureRecognizerDelegate> delegate_;
    std::weak_ptr<View> view_;
    std::shared_ptr<detail::GestureNode> node_;
    // UIKit's _gestureEnvironment: the environment whose events carry this recognizer.
    detail::GestureEnvironment *gestureEnvironment_ = nullptr;
    // _failureRequirements.
    std::vector<std::weak_ptr<GestureRecognizer>> requirements_;
    bool delivered_ = false;
    EventButtonMask buttonMask_ = EventButtonMask::None;
    KeyModifierFlags modifierFlags_ = KeyModifierFlags::None;
    bool keepTouchesOnContinuation_ = false;
    bool actionSent_ = false;
    bool terminalActionSent_ = false;
    bool willBeginAfterSatisfyingFailureRequirements_ = false;
    std::vector<Target> targets_;
    std::function<bool()> shouldBegin_;
    std::function<bool(const PointerEvent &)> shouldReceive_;
    std::function<bool(std::shared_ptr<GestureRecognizer>)> simultaneous_;
    std::vector<PointerKind> allowedPointerKinds_;
    bool exclusivePointerKind_ = true;
    bool cancelsPointersInView_ = true;
    bool delaysPointersBegan_ = false;
    bool delaysPointersEnded_ = true;
};

} // namespace uiui
