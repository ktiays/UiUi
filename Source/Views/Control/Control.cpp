//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/Control/Control.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Interactions/PointerInteraction/PointerInteraction.h"
#include <algorithm>
#include <typeinfo>

namespace uiui {
namespace {
bool contains(ControlEvent events, ControlEvent value) {
    return (events & value) != ControlEvent::None;
}

// The delay of the unhighlight after a lift that highlighted the control.
constexpr double highlightAfterLiftDuration = 0.12;
constexpr double mostlyInsideOutset = 70;

// The control as its pointer interaction's delegate (UIControl conforms to UIPointerInteractionDelegate); it
// forwards to the control's virtual methods and holds the control weakly.
class ControlPointerInteractionDelegate final : public PointerInteractionDelegate {
    public:
    explicit ControlPointerInteractionDelegate(const std::shared_ptr<Control> &control) : control_(control) {}

    std::shared_ptr<PointerRegion> regionForRequest(
        PointerInteraction &interaction,
        const PointerRegionRequest &request,
        const std::shared_ptr<PointerRegion> &defaultRegion
    ) override {
        const auto control = control_.lock();
        return control ? control->pointerInteractionRegionForRequest(interaction, request, defaultRegion)
                       : nullptr;
    }

    std::optional<PointerStyle>
    styleForRegion(PointerInteraction &interaction, const std::shared_ptr<PointerRegion> &region) override {
        const auto control = control_.lock();
        return control ? control->pointerInteractionStyleForRegion(interaction, region) : std::nullopt;
    }

    void willEnterRegion(
        PointerInteraction &interaction,
        const std::shared_ptr<PointerRegion> &region,
        PointerInteractionAnimator &animator
    ) override {
        if (const auto control = control_.lock()) {
            control->pointerInteractionWillEnterRegion(interaction, region, animator);
        }
    }

    void willExitRegion(
        PointerInteraction &interaction,
        const std::shared_ptr<PointerRegion> &region,
        PointerInteractionAnimator &animator
    ) override {
        if (const auto control = control_.lock()) {
            control->pointerInteractionWillExitRegion(interaction, region, animator);
        }
    }

    private:
    std::weak_ptr<Control> control_;
};
} // namespace

std::shared_ptr<PointerInteraction> Control::pointerInteraction() {
    if (!providesCustomPointerInteraction()) {
        return nullptr;
    }
    if (pointerInteraction_) {
        return pointerInteraction_;
    }
    return createPointerInteraction();
}

bool Control::isPointerInteractionEnabled() {
    const auto interaction = pointerInteraction();
    return interaction && interaction->isEnabled();
}

void Control::setPointerInteractionEnabled(bool enabled) {
    if (const auto interaction = pointerInteraction()) {
        interaction->setEnabled(enabled);
    }
}

std::shared_ptr<PointerInteraction> Control::createPointerInteraction() {
    const auto self = std::static_pointer_cast<Control>(shared_from_this());
    pointerInteractionDelegate_ = std::make_shared<ControlPointerInteractionDelegate>(self);
    auto interaction = std::make_shared<PointerInteraction>(pointerInteractionDelegate_);
    interaction->setEnabled(false);
    if (enablesPointerInteractionWhenCreated_) {
        enablesPointerInteractionWhenCreated_ = false;
        interaction->setEnabled(true);
    }
    // UiUi has no proxy pointer interactions (_hasProxyPointerInteraction), so the interaction joins the
    // control.
    addInteraction(interaction);
    pointerInteraction_ = interaction;
    return interaction;
}

void Control::invalidatePointerInteraction() {
    if (pointerInteraction_) {
        pointerInteraction_->invalidate();
    }
}

bool Control::providesCustomPointerInteraction() const {
    return typeid(*this) != typeid(Control);
}

std::shared_ptr<PointerRegion> Control::pointerInteractionRegionForRequest(
    PointerInteraction &, const PointerRegionRequest &, const std::shared_ptr<PointerRegion> &
) {
    return nullptr;
}

std::optional<PointerStyle>
Control::pointerInteractionStyleForRegion(PointerInteraction &, const std::shared_ptr<PointerRegion> &) {
    return std::nullopt;
}

Control::~Control() {
    if (unhighlightTimer_) {
        unhighlightTimer_->invalidate();
    }
}

void Control::setEnabled(bool enabled) {
    if (enabled_ == enabled) {
        return;
    }
    enabled_ = enabled;
    stateDidChange();
}

void Control::cancelTouchTracking() {
    if (!isTracking()) {
        return;
    }
    const auto lifetime = shared_from_this();
    cancelTracking(nullptr);
}

void Control::didMoveFromWindow(
    const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
) {
    View::didMoveFromWindow(fromWindow, toWindow);
    if (!toWindow && isTracking()) {
        cancelTouchTracking();
    }
    if (toWindow && enablesPointerInteractionWhenCreated_ && !pointerInteraction_) {
        pointerInteraction();
    }
}

void Control::setSelected(bool selected) {
    if (selected_ != selected) {
        selected_ = selected;
        stateDidChange();
    }
}

ControlState Control::state() const {
    return static_cast<ControlState>(
        (isHighlighted() ? 1 : 0) | (isEnabled() ? 0 : 2) | (isSelected() ? 4 : 0)
    );
}

std::shared_ptr<View> Control::hitTest(ipr::Point point) {
    if (!isEnabled()) {
        return nullptr;
    }
    return View::hitTest(point);
}

bool Control::shouldTrack() const {
    return isEnabled() && isUserInteractionEnabled();
}

bool Control::pointMostlyInside(ipr::Point point, const Event *) const {
    const auto area = bounds();
    const double minX = area.origin.x - mostlyInsideOutset;
    const double minY = area.origin.y - mostlyInsideOutset;
    const double maxX = area.origin.x + area.size.width + mostlyInsideOutset;
    const double maxY = area.origin.y + area.size.height + mostlyInsideOutset;
    if (point.x >= minX && point.x < maxX && point.y >= minY && point.y < maxY) {
        return true;
    }
    return pointInside(point);
}

void Control::setHighlighted(bool highlighted) {
    if (unhighlightTimer_) {
        const auto timer = std::move(unhighlightTimer_);
        timer->invalidate();
    }
    if (highlighted && !isEnabled()) {
        return;
    }
    if (highlighted_ != highlighted) {
        highlighted_ = highlighted;
        stateDidChange();
    }
}

void Control::unhighlight() {
    setHighlighted(false);
}

void Control::setAction(Action action) {
    if (primaryAction_) {
        removeAction(*primaryAction_);
        primaryAction_.reset();
    }
    if (action) {
        primaryAction_ = addAction(std::move(action), ControlEvent::PrimaryActionTriggered);
    }
}

uint64_t Control::addAction(Action action, ControlEvent events) {
    const auto identifier = nextActionIdentifier_++;
    actions_.push_back({identifier, events, std::move(action), {}, {}, false});
    return identifier;
}

uint64_t
Control::addTarget(const std::shared_ptr<Responder> &target, std::string action, ControlEvent events) {
    const auto identifier = nextActionIdentifier_++;
    actions_.push_back({identifier, events, {}, target, std::move(action), !target});
    return identifier;
}

void Control::removeAction(uint64_t identifier) {
    std::erase_if(actions_, [&](const auto &entry) { return entry.identifier == identifier; });
    if (primaryAction_ == identifier) {
        primaryAction_.reset();
    }
}

void Control::sendActionsForControlEvents(ControlEvent events) {
    sendActionsForEvents(events, nullptr);
}

void Control::sendActionsForEvents(ControlEvent events, const Event *event) {
    const auto self = std::static_pointer_cast<Control>(shared_from_this());
    const auto snapshot = actions_;
    for (const auto &entry : snapshot) {
        if (!contains(events, entry.events)) {
            continue;
        }
        if (entry.callback) {
            entry.callback(self);
        } else if (const auto target = entry.target.lock(); target || entry.usesResponderChain) {
            Responder::sendAction(entry.action, target, self, event);
        }
    }
    if (contains(controlEventsForActionTriggered(), events)) {
        sendActionsForEvents(ControlEvent::PrimaryActionTriggered, event);
    }
}

std::shared_ptr<Touch> Control::firstTouchForEvent(const Event &event) const {
    return event.firstTouchForView(*this);
}

void Control::touchesBegan(const Touches &touches, const Event &event) {
    const auto lifetime = shared_from_this();
    const auto buttons = event.buttonMask();
    if (buttons != EventButtonMask::None && (buttons & requiredButtonMask_) == EventButtonMask::None) {
        Responder::touchesBegan(touches, event);
        return;
    }
    if (!shouldTrack()) {
        Responder::touchesBegan(touches, event);
        return;
    }
    const auto touch = firstTouchForEvent(event);
    if (!touch) {
        return;
    }
    setTracking(beginTracking(touch, event));
    if (!isTracking()) {
        return;
    }
    touchInside_ = true;
    touchDragged_ = false;
    setHighlighted(true);
    sendActionsForEvents(ControlEvent::TouchDown, &event);
    if (touch->tapCount() >= 2) {
        sendActionsForEvents(ControlEvent::TouchDownRepeat, &event);
    }
}

void Control::touchesMoved(const Touches &touches, const Event &event) {
    if (!isTracking()) {
        Responder::touchesMoved(touches, event);
        return;
    }
    const auto lifetime = shared_from_this();
    const auto touch = firstTouchForEvent(event);
    if (!touch) {
        return;
    }
    setTracking(continueTracking(touch, event));
    if (!isTracking()) {
        return;
    }
    const auto location = touch->locationInView(shared_from_this());
    const bool inside = location && pointMostlyInside(*location, &event);
    const bool wasInside = touchInside_;
    touchInside_ = inside;
    setHighlighted(inside);
    if (wasInside != touchInside_) {
        sendActionsForEvents(
            touchInside_ ? ControlEvent::TouchDragEnter : ControlEvent::TouchDragExit, &event
        );
    }
    touchDragged_ = true;
    sendActionsForEvents(
        touchInside_ ? ControlEvent::TouchDragInside : ControlEvent::TouchDragOutside, &event
    );
}

void Control::touchesEnded(const Touches &touches, const Event &event) {
    if (!isTracking()) {
        Responder::touchesEnded(touches, event);
        return;
    }
    const auto lifetime = shared_from_this();
    const auto touch = firstTouchForEvent(event);
    if (!touch) {
        return;
    }
    const auto location = touch->locationInView(shared_from_this());
    const bool inside = location && pointMostlyInside(*location, &event);
    bool highlightedByLift = false;
    if (!isHighlighted() && inside) {
        highlightedByLift = true;
        setHighlighted(true);
    }
    if (inside != touchInside_) {
        touchInside_ = inside;
        sendActionsForEvents(
            touchInside_ ? ControlEvent::TouchDragEnter : ControlEvent::TouchDragExit, &event
        );
    }
    endTracking(touch, event);
    setTracking(false);
    touchDragged_ = false;
    sendActionsForEvents(inside ? ControlEvent::TouchUpInside : ControlEvent::TouchUpOutside, &event);
    if (highlightedByLift) {
        if (const auto dispatcher = EventDispatcher::eventDispatcherForView(*this)) {
            const std::weak_ptr<Control> weak = std::static_pointer_cast<Control>(shared_from_this());
            auto timer = Timer::create(highlightAfterLiftDuration, false, [weak](Timer &) {
                if (const auto control = weak.lock()) {
                    control->unhighlightTimer_.reset();
                    control->unhighlight();
                }
            });
            // UIKit's delayed perform outlives any window, so the unhighlight happens even when the
            // dispatcher goes away first.
            timer->setFiresOnTeardown(true);
            if (unhighlightTimer_) {
                unhighlightTimer_->invalidate();
            }
            unhighlightTimer_ = timer;
            dispatcher->addTimer(timer);
        } else {
            setHighlighted(false);
        }
    } else {
        setHighlighted(false);
    }
    touchInside_ = false;
}

void Control::touchesCancelled(const Touches &, const Event &event) {
    if (isTracking()) {
        const auto lifetime = shared_from_this();
        cancelTracking(&event);
    }
}

bool Control::beginTracking(const std::shared_ptr<Touch> &, const Event &) {
    return true;
}

bool Control::continueTracking(const std::shared_ptr<Touch> &, const Event &) {
    return true;
}

void Control::endTracking(const std::shared_ptr<Touch> &, const Event &) {}

void Control::cancelTracking(const Event *event) {
    setTracking(false);
    if (isHighlighted()) {
        setHighlighted(false);
    }
    sendActionsForEvents(ControlEvent::TouchCancel, event);
}

void Control::stateDidChange() {
    layer()->setNeedsRedraw();
}
} // namespace uiui
