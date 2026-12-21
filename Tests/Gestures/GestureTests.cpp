//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "UiUi/Gestures/SwipeGestureRecognizer/SwipeGestureRecognizer.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "UiUi/Gestures/PinchGestureRecognizer/PinchGestureRecognizer.h"
#include "UiUi/Gestures/RotationGestureRecognizer/RotationGestureRecognizer.h"
#include "UiUi/Views/Control/Control.h"
#include "UiUi/Gestures/ContinuousSelectionGestureRecognizer/ContinuousSelectionGestureRecognizer.h"
#include "UiUi/Gestures/HoverGestureRecognizer/HoverGestureRecognizer.h"
#include "UiUi/Gestures/ScreenEdgePanGestureRecognizer/ScreenEdgePanGestureRecognizer.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include "Tests/Support/ScrollInput.h"
#include "Tests/Support/TouchInput.h"
#include "Tests/Support/GestureActions.h"

namespace {
void require(bool value, const char *message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

struct Fixture {
    std::shared_ptr<uiui::View> root = std::make_shared<uiui::View>();
    std::shared_ptr<uiui::Control> control = std::make_shared<uiui::Control>();
    std::shared_ptr<uiui::EventDispatcher> dispatcher;
    int clicks = 0;

    Fixture() {
        root->setFrame({0, 0, 400, 400});
        control->setFrame({0, 0, 400, 400});
        root->addSubview(control);
        // A plain control sends no PrimaryActionTriggered, so the fixture counts TouchUpInside.
        control->addAction([this](auto) { ++clicks; }, uiui::ControlEvent::TouchUpInside);
        dispatcher = uiui::EventDispatcher::create(root);
    }

    void event(uint64_t id, uiui::PointerPhase phase, double x, double y, double time) {
        uiui::testing::sendTouch(dispatcher, {id, phase, {x, y}, time, uiui::PointerKind::Touch});
    }

    void tap(uint64_t id, double time) {
        event(id, uiui::PointerPhase::Began, 100, 100, time);
        event(id, uiui::PointerPhase::Ended, 100, 100, time + 0.05);
    }
};

void recognitionAndCancellation() {
    Fixture f;
    auto pan = std::make_shared<uiui::PanGestureRecognizer>();
    std::vector<uiui::GestureState> states;
    double translation = 0;
    const auto panTarget = uiui::testing::addAction(pan, [&](auto gesture) {
        states.push_back(gesture->state());
        translation = pan->translation().x;
    });
    f.root->addGestureRecognizer(pan);
    f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
    require(f.control->isHighlighted(), "View did not receive initial touch");
    f.event(1, uiui::PointerPhase::Moved, 110, 100, 1.1);
    require(!f.control->isHighlighted(), "Pan did not cancel control touch");
    f.event(1, uiui::PointerPhase::Moved, 125, 100, 1.2);
    f.event(1, uiui::PointerPhase::Ended, 125, 100, 1.3);
    require(
        states ==
            std::vector{uiui::GestureState::Began, uiui::GestureState::Changed, uiui::GestureState::Ended},
        "Pan state sequence incorrect"
    );
    require(f.clicks == 0 && translation == 15, "Pan activated control or lost translation");
    require(pan->translation().x == 0, "The ended pan was not reset once its failure subgraph settled");
    f.tap(2, 2);
    require(
        f.clicks == 1 && pan->state() == uiui::GestureState::Possible,
        "Recognizer did not reset or release failed touch"
    );
}

void failureDependencies() {
    Fixture f;
    auto single = std::make_shared<uiui::TapGestureRecognizer>();
    auto twice = std::make_shared<uiui::TapGestureRecognizer>(2);
    single->requireFailureOf(twice);
    f.control->addGestureRecognizer(single);
    f.control->addGestureRecognizer(twice);
    int singles = 0;
    int doubles = 0;
    const auto singleTarget = uiui::testing::addAction(single, [&singles](auto) { ++singles; });
    const auto twiceTarget = uiui::testing::addAction(twice, [&doubles](auto) { ++doubles; });
    f.tap(1, 1);
    require(!singles && !doubles && !f.clicks, "Single tap did not wait for double tap");
    f.dispatcher->update(1.4);
    require(singles == 1 && doubles == 0 && f.clicks == 0, "Single tap failed to resolve after timeout");
    f.tap(2, 2);
    f.tap(3, 2.15);
    require(singles == 1 && doubles == 1 && f.clicks == 0, "Double tap did not defeat pending single tap");
    twice->requireFailureOf(single);
    twice->removeFailureRequirement(single);
    single->requireFailureOf(single);
}

// A target with two actions, one taking the recognizer and one taking nothing.
struct OrderTarget {
    std::vector<int> *order = nullptr;
    int identifier = 0;

    void recognized(uiui::GestureRecognizer &) {
        order->push_back(identifier);
    }

    void bare() {
        order->push_back(identifier * 10);
    }

    void tap(uiui::TapGestureRecognizer &) {
        order->push_back(identifier * 100);
    }
};

void targetActions() {
    std::vector<int> order;
    auto first = std::make_shared<OrderTarget>(OrderTarget{&order, 1});
    auto second = std::make_shared<OrderTarget>(OrderTarget{&order, 2});
    {
        Fixture f;
        auto tap = std::make_shared<uiui::TapGestureRecognizer>();
        f.control->addGestureRecognizer(tap);
        tap->addTarget(first, &OrderTarget::recognized);
        tap->addTarget(second, &OrderTarget::recognized);
        tap->addTarget(first, &OrderTarget::bare);
        tap->addTarget(first, &OrderTarget::tap);
        // The same pair again adds nothing.
        tap->addTarget(first, &OrderTarget::recognized);
        f.tap(1, 1);
        require(order == std::vector{1, 2, 10, 100}, "Targets were not sent in registration order once each");
        order.clear();
        // An action names a recognizer class the recognizer does not belong to.
        bool threw = false;
        try {
            auto pan = std::make_shared<uiui::PanGestureRecognizer>();
            pan->addTarget(first, &OrderTarget::tap);
        } catch (const std::invalid_argument &) {
            threw = true;
        }
        require(threw, "An action for another recognizer class was accepted");
        // A target and action removes only that pair; a target alone removes all of the target's pairs.
        tap->removeTarget(first, &OrderTarget::bare);
        f.tap(2, 2);
        require(order == std::vector{1, 2, 100}, "removeTarget with an action removed other pairs");
        order.clear();
        tap->removeTarget(second);
        f.tap(3, 3);
        require(order == std::vector{1, 100}, "removeTarget without an action kept the target's pairs");
        order.clear();
        // A null target with an action removes that action for every target.
        tap->addTarget(second, &OrderTarget::recognized);
        tap->removeTarget(nullptr, &OrderTarget::recognized);
        f.tap(4, 4);
        require(order == std::vector{100}, "removeTarget(nullptr, action) kept the action");
        order.clear();
        tap->removeTarget(nullptr);
        f.tap(5, 5);
        require(order.empty(), "removeTarget(nullptr) kept targets");
    }
    {
        // A target released while registered receives nothing, and its pair matches any target when
        // removed, as a pair whose weak target loads nil does in UIKit.
        Fixture f;
        auto tap = std::make_shared<uiui::TapGestureRecognizer>();
        f.control->addGestureRecognizer(tap);
        auto released = std::make_shared<OrderTarget>(OrderTarget{&order, 3});
        std::weak_ptr<OrderTarget> weakReleased = released;
        tap->addTarget(released, &OrderTarget::recognized);
        tap->addTarget(first, &OrderTarget::recognized);
        released.reset();
        require(weakReleased.expired(), "The recognizer retained its target");
        f.tap(1, 1);
        require(order == std::vector{1}, "A released target received an action");
        order.clear();
        tap->removeTarget(second, &OrderTarget::recognized);
        tap->removeTarget(first, &OrderTarget::recognized);
        f.tap(2, 2);
        require(order.empty(), "The released target's pair or the named pair survived removal");
    }
    {
        // Pairs an action adds or removes take effect from the next send (the sending copy).
        Fixture f;
        auto tap = std::make_shared<uiui::TapGestureRecognizer>();
        f.control->addGestureRecognizer(tap);
        int added = 0;
        std::shared_ptr<uiui::testing::ActionTarget> late;
        const auto remover = uiui::testing::addAction(tap, [&](auto recognizer) {
            recognizer->removeTarget(second);
            if (!late) {
                late = uiui::testing::addAction(recognizer, [&](auto) { ++added; });
            }
        });
        tap->addTarget(second, &OrderTarget::recognized);
        f.tap(1, 1);
        require(order == std::vector{2} && added == 0, "An action changed the pairs of the send in progress");
        order.clear();
        f.tap(2, 2);
        require(order.empty() && added == 1, "Pairs changed by an action did not apply to the next send");
    }
}

// Two objects that share one owner (aliasing pointers) are two targets: UIKit compares the loaded objects.
void aliasedTargetsAreDistinct() {
    std::vector<int> order;

    struct Pair {
        OrderTarget first;
        OrderTarget second;
    };

    auto owner = std::make_shared<Pair>(Pair{{&order, 1}, {&order, 2}});
    const std::shared_ptr<OrderTarget> first(owner, &owner->first);
    const std::shared_ptr<OrderTarget> second(owner, &owner->second);
    Fixture f;
    auto tap = std::make_shared<uiui::TapGestureRecognizer>();
    f.control->addGestureRecognizer(tap);
    tap->addTarget(first, &OrderTarget::recognized);
    tap->addTarget(second, &OrderTarget::recognized);
    f.tap(1, 1);
    require(order == std::vector{1, 2}, "An aliased target was taken for the other object");
    order.clear();
    tap->removeTarget(second);
    f.tap(2, 2);
    require(order == std::vector{1}, "Removing one aliased target removed the other");
}

void recognizerName() {
    auto tap = std::make_shared<uiui::TapGestureRecognizer>();
    require(tap->name().empty(), "A new recognizer has a name");
    tap->setName("com.example.tap");
    require(
        tap->name() == "com.example.tap" && tap->node()->tag() == "com.example.tap", "The name is not the tag"
    );
    tap->setName({});
    require(tap->name().empty(), "The name was not cleared");
}

void buttonMaskAndModifierFlags() {
    using uiui::EventButtonMask;
    using uiui::KeyModifierFlags;
    Fixture f;
    auto pan = std::make_shared<uiui::PanGestureRecognizer>();
    f.root->addGestureRecognizer(pan);
    std::vector<std::pair<EventButtonMask, KeyModifierFlags>> seen;
    const auto panTarget = uiui::testing::addAction(pan, [&](auto recognizer) {
        seen.emplace_back(recognizer->buttonMask(), recognizer->modifierFlags());
    });
    const auto frame = [&](uiui::PointerPhase phase,
                           double x,
                           double time,
                           EventButtonMask buttons,
                           KeyModifierFlags modifiers) {
        uiui::TouchContact contact;
        contact.identifier = 7;
        contact.phase = phase;
        contact.location = {x, 100};
        contact.kind = uiui::PointerKind::Mouse;
        f.dispatcher->dispatchTouches({time, {contact}, buttons, modifiers});
    };
    frame(uiui::PointerPhase::Began, 100, 1, EventButtonMask::Primary, KeyModifierFlags::None);
    require(
        pan->buttonMask() == EventButtonMask::Primary && pan->modifierFlags() == KeyModifierFlags::None,
        "touchesBegan did not cache the event's buttons"
    );
    frame(
        uiui::PointerPhase::Moved,
        130,
        1.1,
        EventButtonMask::Primary | EventButtonMask::Secondary,
        KeyModifierFlags::Shift | KeyModifierFlags::Command
    );
    require(
        !seen.empty() && seen.back().first == (EventButtonMask::Primary | EventButtonMask::Secondary) &&
            seen.back().second == (KeyModifierFlags::Shift | KeyModifierFlags::Command),
        "The pan's action did not see the moved event's buttons and modifiers"
    );
    frame(uiui::PointerPhase::Ended, 130, 1.2, EventButtonMask::None, KeyModifierFlags::Shift);
    require(
        seen.back().first == EventButtonMask::None && seen.back().second == KeyModifierFlags::Shift,
        "touchesEnded did not update the cached properties before the ended action"
    );
    require(
        pan->buttonMask() == EventButtonMask::None && pan->modifierFlags() == KeyModifierFlags::None,
        "Reset kept the cached properties"
    );
    require(
        uiui::eventButtonMaskForButtonNumber(1) == EventButtonMask::Primary &&
            uiui::eventButtonMaskForButtonNumber(2) == EventButtonMask::Secondary,
        "Button numbers do not map to the mask"
    );
}

struct VetoingView : uiui::View {
    bool allows = false;
    int queries = 0;

    bool gestureRecognizerShouldBegin(const uiui::GestureRecognizer &) override {
        ++queries;
        return allows;
    }
};

struct VetoingDelegateView : VetoingView, uiui::GestureRecognizerDelegate {
    bool gestureRecognizerShouldBegin(const uiui::GestureRecognizer &recognizer) override {
        return VetoingView::gestureRecognizerShouldBegin(recognizer);
    }
};

void touchedViewsVetoRecognition() {
    auto root = std::make_shared<uiui::View>();
    auto middle = std::make_shared<VetoingView>();
    auto leaf = std::make_shared<VetoingView>();
    root->setFrame({0, 0, 400, 400});
    middle->setFrame({0, 0, 400, 400});
    leaf->setFrame({50, 50, 100, 100});
    root->addSubview(middle);
    middle->addSubview(leaf);
    auto dispatcher = uiui::EventDispatcher::create(root);
    auto pan = std::make_shared<uiui::PanGestureRecognizer>();
    root->addGestureRecognizer(pan);
    double time = 1;
    // The recognizer's state as its last action reported it during the movement: a vetoed pan sends no
    // action and resets at once, so it reads Failed here.
    const auto drag = [&](uint64_t id, double x, double y) {
        auto state = uiui::GestureState::Failed;
        const auto panTarget =
            uiui::testing::addAction(pan, [&](auto recognizer) { state = recognizer->state(); });
        uiui::testing::sendTouch(
            dispatcher, {id, uiui::PointerPhase::Began, {x, y}, time += .1, uiui::PointerKind::Touch}
        );
        uiui::testing::sendTouch(
            dispatcher, {id, uiui::PointerPhase::Moved, {x + 40, y}, time += .1, uiui::PointerKind::Touch}
        );
        const auto result = state;
        uiui::testing::sendTouch(
            dispatcher, {id, uiui::PointerPhase::Ended, {x + 40, y}, time += .1, uiui::PointerKind::Touch}
        );
        return result;
    };
    require(
        drag(1, 100, 100) == uiui::GestureState::Failed, "The touched view did not veto an ancestor's pan"
    );
    require(
        leaf->queries == 1 && middle->queries == 0, "Views other than the touch's hit-test view were asked"
    );
    leaf->allows = true;
    require(drag(2, 100, 100) == uiui::GestureState::Began, "An allowing touched view blocked the pan");
    const int leafQueries = leaf->queries;
    require(drag(3, 300, 300) == uiui::GestureState::Failed, "The background's own veto was not asked");
    require(
        middle->queries == 1 && leaf->queries == leafQueries,
        "The middle view's veto was not asked once, or the leaf was asked for a touch outside it"
    );
    pan->setCancelsTouchesInView(false);
    const int asked = middle->queries;
    require(drag(4, 300, 300) == uiui::GestureState::Began, "A non-cancelling pan asked the touched view");
    require(middle->queries == asked, "A recognizer that does not cancel touches queried views");

    require(pan->isGestureType(uiui::GestureType::Pan), "A pan is not a pan");
    require(!pan->isGestureType(uiui::GestureType::Tap), "A pan claimed to be a tap");
    require(
        std::make_shared<uiui::ScreenEdgePanGestureRecognizer>()->isGestureType(uiui::GestureType::Pan),
        "A screen-edge pan must inherit the pan kind"
    );
    require(
        !std::make_shared<uiui::ContinuousSelectionGestureRecognizer>()->isGestureType(
            uiui::GestureType::Pan
        ),
        "A plain recognizer claimed a kind"
    );

    // A delegate that is also the touched view is asked once, as a view.
    auto owner = std::make_shared<VetoingDelegateView>();
    owner->setFrame({0, 0, 400, 400});
    owner->allows = true;
    auto host = std::make_shared<uiui::View>();
    host->setFrame({0, 0, 400, 400});
    host->addSubview(owner);
    auto hostDispatcher = uiui::EventDispatcher::create(host);
    auto delegated = std::make_shared<uiui::PanGestureRecognizer>();
    delegated->setDelegate(std::shared_ptr<uiui::GestureRecognizerDelegate>(owner, owner.get()));
    host->addGestureRecognizer(delegated);
    uiui::testing::sendTouch(
        hostDispatcher, {1, uiui::PointerPhase::Began, {100, 100}, 1, uiui::PointerKind::Touch}
    );
    uiui::testing::sendTouch(
        hostDispatcher, {1, uiui::PointerPhase::Moved, {140, 100}, 1.1, uiui::PointerKind::Touch}
    );
    require(delegated->state() == uiui::GestureState::Began, "The delegate view did not allow the pan");
    require(owner->queries == 1, "A delegate that is the touched view was asked twice");
}

struct DependentPan : uiui::PanGestureRecognizer {
    int queries = 0;
    bool imposesRequirement = true;

    bool needsDynamicDependentRequirementForGestureRecognizer(const uiui::GestureRecognizer &other) override {
        ++queries;
        return imposesRequirement && other.isGestureType(uiui::GestureType::Pan);
    }
};

void dynamicRequirements() {
    auto root = std::make_shared<uiui::View>();
    auto child = std::make_shared<uiui::View>();
    root->setFrame({0, 0, 400, 400});
    child->setFrame({0, 0, 400, 400});
    root->addSubview(child);
    auto dispatcher = uiui::EventDispatcher::create(root);
    auto outer = std::make_shared<DependentPan>();
    outer->setHysteresis(30);
    root->addGestureRecognizer(outer);
    auto inner = std::make_shared<uiui::PanGestureRecognizer>();
    child->addGestureRecognizer(inner);
    double time = 1;
    const auto send = [&](uiui::PointerPhase phase, double x) {
        uiui::testing::sendTouch(dispatcher, {1, phase, {x, 100}, time += .02, uiui::PointerKind::Touch});
    };
    int innerActions = 0;
    const auto innerTarget = uiui::testing::addAction(inner, [&](auto) { ++innerActions; });
    send(uiui::PointerPhase::Began, 100);
    send(uiui::PointerPhase::Moved, 115);
    // A blocked recognizer reads the phase it requested and sends no action while it waits.
    require(
        innerActions == 0 && inner->state() == uiui::GestureState::Began &&
            inner->hasUnmetFailureRequirements(),
        "A dependent requirement did not make the pan wait"
    );
    send(uiui::PointerPhase::Moved, 90);
    send(uiui::PointerPhase::Moved, 60);
    require(outer->queries == 1, "The dependent requirement was asked more than once per pair");
    send(uiui::PointerPhase::Ended, 60);
    outer->imposesRequirement = false;
    send(uiui::PointerPhase::Began, 100);
    send(uiui::PointerPhase::Moved, 115);
    require(inner->state() == uiui::GestureState::Began, "A pan without requirement waited");
    send(uiui::PointerPhase::Ended, 115);

    // _setHysteresis:0 begins at the first movement, measuring from it on.
    auto immediate = std::make_shared<uiui::PanGestureRecognizer>();
    immediate->setHysteresis(0);
    auto solo = std::make_shared<uiui::View>();
    solo->setFrame({0, 0, 400, 400});
    solo->addGestureRecognizer(immediate);
    auto soloDispatcher = uiui::EventDispatcher::create(solo);
    uiui::testing::sendTouch(
        soloDispatcher, {2, uiui::PointerPhase::Began, {100, 100}, time += .02, uiui::PointerKind::Touch}
    );
    uiui::testing::sendTouch(
        soloDispatcher, {2, uiui::PointerPhase::Moved, {101.5, 100}, time += .02, uiui::PointerKind::Touch}
    );
    require(
        immediate->state() == uiui::GestureState::Began && immediate->translation().x == 1.5,
        "A pan without hysteresis did not begin at its first movement"
    );
    uiui::testing::sendTouch(
        soloDispatcher, {2, uiui::PointerPhase::Ended, {101.5, 100}, time += .02, uiui::PointerKind::Touch}
    );
    bool rejected = false;
    try {
        immediate->setHysteresis(-1);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    require(rejected, "A negative hysteresis was accepted");
}

void delayAndTimer() {
    Fixture f;
    auto press = std::make_shared<uiui::LongPressGestureRecognizer>();
    press->setDelaysPointersBegan(true);
    f.control->addGestureRecognizer(press);
    int began = 0;
    int cancelled = 0;
    const auto pressTarget = uiui::testing::addAction(press, [&](auto gesture) {
        if (gesture->state() == uiui::GestureState::Began) {
            ++began;
        }
        if (gesture->state() == uiui::GestureState::Cancelled) {
            ++cancelled;
        }
    });
    f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
    require(!f.control->isHighlighted(), "delaysPointersBegan not respected");
    f.event(1, uiui::PointerPhase::Moved, 130, 100, 1.1);
    require(f.control->isHighlighted(), "Failed gesture did not replay delayed begin");
    f.event(1, uiui::PointerPhase::Ended, 130, 100, 1.2);
    require(f.clicks == 1, "Delayed sequence did not reach control");
    f.event(2, uiui::PointerPhase::Began, 100, 100, 2);
    f.dispatcher->update(2.6);
    require(began == 1 && !f.control->isHighlighted(), "Stationary long press failed");
    f.dispatcher->cancelAllPointers();
    require(cancelled == 1 && f.clicks == 1, "Host interruption did not cancel continuous gesture");
}

void simultaneousAndLifetime() {
    Fixture f;
    auto pinch = std::make_shared<uiui::PinchGestureRecognizer>();
    auto rotation = std::make_shared<uiui::RotationGestureRecognizer>();
    pinch->setSimultaneousRecognition([](auto) { return true; });
    f.root->addGestureRecognizer(pinch);
    f.root->addGestureRecognizer(rotation);
    f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
    f.event(2, uiui::PointerPhase::Began, 200, 100, 1.01);
    f.event(2, uiui::PointerPhase::Moved, 230, 120, 1.1);
    require(
        pinch->state() == uiui::GestureState::Began && rotation->state() == uiui::GestureState::Began,
        "Simultaneous pinch and rotation not recognized"
    );
    require(pinch->scale() > 1.2 && rotation->rotation() > 0.01, "Two-touch geometry incorrect");
    uiui::GestureState pinchState = uiui::GestureState::Possible;
    const auto pinchTarget =
        uiui::testing::addAction(pinch, [&](auto recognizer) { pinchState = recognizer->state(); });
    f.dispatcher->cancelAllPointers();
    require(pinchState == uiui::GestureState::Cancelled, "Pinch cancellation missing");
    pinch->removeTarget(nullptr);
    f.root->removeGestureRecognizer(pinch);
    std::weak_ptr<uiui::GestureRecognizer> weak = pinch;
    pinch.reset();
    require(weak.expired(), "Environment retains removed recognizer");
    auto pan = std::make_shared<uiui::PanGestureRecognizer>();
    f.root->addGestureRecognizer(pan);
    f.event(3, uiui::PointerPhase::Began, 100, 100, 2);
    f.event(3, uiui::PointerPhase::Moved, 150, 100, 2.1);
    // Removal from the view fails the node at once (removedFromContainer); the failure subgraph settles,
    // and the recognizer resets, at the next update.
    f.root->removeGestureRecognizer(pan);
    require(pan->state() == uiui::GestureState::Cancelled, "Detached recognizer not cancelled");
    f.dispatcher->update(2.2);
    require(pan->state() == uiui::GestureState::Possible, "Detached recognizer did not reset");
    f.event(3, uiui::PointerPhase::Ended, 150, 100, 2.3);
    require(
        f.dispatcher->activePointerCount() == 0,
        "Cancelled view retained an ended pointer after recognizer removal"
    );
}

void branchAndNativeCancellation() {
    Fixture f;
    auto other = std::make_shared<uiui::View>();
    other->setFrame({200, 0, 200, 400});
    f.root->addSubview(other);
    auto first = std::make_shared<uiui::PanGestureRecognizer>();
    auto second = std::make_shared<uiui::PanGestureRecognizer>();
    f.control->addGestureRecognizer(first);
    other->addGestureRecognizer(second);
    f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
    f.event(2, uiui::PointerPhase::Began, 300, 100, 1.01);
    f.event(1, uiui::PointerPhase::Moved, 110, 100, 1.1);
    f.event(2, uiui::PointerPhase::Moved, 310, 100, 1.11);
    require(
        first->state() == uiui::GestureState::Began && second->state() == uiui::GestureState::Began,
        "Unrelated touch branches prevented each other"
    );
    f.dispatcher->cancelAllPointers();
    first->setAllowedScrollTypesMask(uiui::ScrollTypeMask::All);
    second->setAllowedScrollTypesMask(uiui::ScrollTypeMask::All);
    // The scroll event hit-tests its recognizers when its sequence begins and keeps them.
    f.dispatcher->dispatchScroll(uiui::testing::trackpadScroll({100, 100}, {}, 2, uiui::InputPhase::Began));
    f.dispatcher->dispatchScroll(
        uiui::testing::trackpadScroll({300, 100}, {0, 15}, 2.1, uiui::InputPhase::Changed)
    );
    require(
        first->translation().y == 5 && second->state() == uiui::GestureState::Possible &&
            second->translation().y == 0,
        "Scroll changed target midway through sequence"
    );
    f.dispatcher->dispatchScroll(
        uiui::testing::trackpadScroll({300, 100}, {0, 5}, 2.15, uiui::InputPhase::Changed)
    );
    uiui::GestureState firstState = first->state();
    const auto firstTarget =
        uiui::testing::addAction(first, [&](auto recognizer) { firstState = recognizer->state(); });
    // Hiding the recognizer's view changes nothing for it; removing the recognizer from its view fails its
    // node at once with removedFromContainer, which cancels it.
    f.control->setHidden(true);
    f.dispatcher->update(2.2);
    require(
        first->state() == uiui::GestureState::Changed && firstState != uiui::GestureState::Cancelled,
        "A hidden view's scroll recognizer was cancelled"
    );
    f.control->setHidden(false);
    auto swipe = std::make_shared<uiui::SwipeGestureRecognizer>();
    f.control->removeGestureRecognizer(first);
    require(firstState == uiui::GestureState::Cancelled, "A removed scroll recognizer was not cancelled");
    f.control->addGestureRecognizer(swipe);
    uiui::GestureState swipeState = uiui::GestureState::Possible;
    const auto swipeTarget =
        uiui::testing::addAction(swipe, [&](auto recognizer) { swipeState = recognizer->state(); });
    f.event(3, uiui::PointerPhase::Began, 50, 100, 3);
    f.event(3, uiui::PointerPhase::Moved, 120, 100, 3.2);
    f.event(3, uiui::PointerPhase::Ended, 120, 100, 3.3);
    require(swipeState == uiui::GestureState::Ended, "Swipe not recognized");
}

void contactLifecycleAndSetters() {
    {
        Fixture f;
        auto selection = std::make_shared<uiui::ContinuousSelectionGestureRecognizer>();
        selection->setAllowableMovement({5, 5});
        f.root->addGestureRecognizer(selection);
        uiui::GestureState last = uiui::GestureState::Possible;
        const auto selectionTarget =
            uiui::testing::addAction(selection, [&](auto recognizer) { last = recognizer->state(); });
        f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
        f.event(1, uiui::PointerPhase::Ended, 200, 100, 1.1);
        require(last == uiui::GestureState::Ended, "Selection rechecked slop on lift");
    }
    {
        Fixture f;
        auto press = std::make_shared<uiui::LongPressGestureRecognizer>();
        press->setMinimumPressDuration(0);
        f.root->addGestureRecognizer(press);
        f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
        require(press->state() == uiui::GestureState::Began, "Zero-duration hold was deferred");
        f.event(1, uiui::PointerPhase::Moved, 200, 200, 1.1);
        require(press->state() == uiui::GestureState::Changed, "Active hold failed movement slop");
        uiui::GestureState last = uiui::GestureState::Possible;
        const auto pressTarget =
            uiui::testing::addAction(press, [&](auto recognizer) { last = recognizer->state(); });
        f.event(1, uiui::PointerPhase::Ended, 200, 200, 1.2);
        require(last == uiui::GestureState::Ended, "Hold did not end");
    }
    {
        Fixture f;
        auto tap = std::make_shared<uiui::TapGestureRecognizer>();
        tap->setNumberOfTouchesRequired(2);
        f.root->addGestureRecognizer(tap);
        uiui::GestureState last = uiui::GestureState::Possible;
        const auto tapTarget =
            uiui::testing::addAction(tap, [&](auto recognizer) { last = recognizer->state(); });
        f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
        f.event(2, uiui::PointerPhase::Began, 200, 100, 1.1);
        f.event(1, uiui::PointerPhase::Ended, 300, 100, 1.2);
        require(tap->state() == uiui::GestureState::Possible, "Chord tap ended with one contact remaining");
        f.event(2, uiui::PointerPhase::Ended, 200, 100, 1.3);
        require(last == uiui::GestureState::Ended, "Two-contact tap failed");
    }
    {
        Fixture f;
        auto pinch = std::make_shared<uiui::PinchGestureRecognizer>();
        f.root->addGestureRecognizer(pinch);
        uiui::GestureState last = uiui::GestureState::Possible;
        const auto pinchTarget =
            uiui::testing::addAction(pinch, [&](auto recognizer) { last = recognizer->state(); });
        f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
        f.event(2, uiui::PointerPhase::Began, 200, 100, 1.01);
        f.event(2, uiui::PointerPhase::Moved, 230, 100, 1.1);
        require(std::abs(pinch->scale() - 130.0 / 108.0) < 1e-9, "Pinch dead zone was not removed");
        pinch->setScale(2);
        f.event(2, uiui::PointerPhase::Ended, 300, 100, 1.2);
        require(
            // The lift sets no state; the environment's ensureUpdated: reports another change.
            pinch->state() == uiui::GestureState::Changed && pinch->scale() == 2,
            "Pinch ended or sampled geometry on first lift"
        );
        f.event(3, uiui::PointerPhase::Began, 230, 100, 1.3);
        f.event(3, uiui::PointerPhase::Moved, 243, 100, 1.4);
        require(std::abs(pinch->scale() - 2.2) < 1e-9, "Replacement pinch contact jumped");
        f.event(3, uiui::PointerPhase::Ended, 243, 100, 1.5);
        f.event(1, uiui::PointerPhase::Ended, 100, 100, 1.6);
        require(last == uiui::GestureState::Ended, "Pinch did not finish on last lift");
    }
}

void precedingTapRequiresAnotherHold() {
    Fixture f;
    auto press = std::make_shared<uiui::LongPressGestureRecognizer>();
    press->setNumberOfTapsRequired(1);
    f.root->addGestureRecognizer(press);
    int actions = 0;
    const auto pressTarget = uiui::testing::addAction(press, [&](auto) { ++actions; });
    f.tap(1, 1);
    f.dispatcher->update(1.5);
    require(
        actions == 0 && press->state() == uiui::GestureState::Possible,
        "Preparatory tap recognized without a held contact, or its failure did not reset"
    );
    f.tap(2, 2);
    f.event(3, uiui::PointerPhase::Began, 100, 100, 2.2);
    f.dispatcher->update(2.71);
    require(actions == 1 && press->state() == uiui::GestureState::Began, "Tap followed by hold failed");
    f.dispatcher->cancelAllPointers();
}

void pendingContinuousAdmission() {
    Fixture f;
    auto pan = std::make_shared<uiui::PanGestureRecognizer>();
    auto doubleTap = std::make_shared<uiui::TapGestureRecognizer>(2);
    pan->requireFailureOf(doubleTap);
    f.root->addGestureRecognizer(pan);
    f.root->addGestureRecognizer(doubleTap);
    std::vector<uiui::GestureState> states;
    const auto panTarget =
        uiui::testing::addAction(pan, [&](auto recognizer) { states.push_back(recognizer->state()); });
    f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
    f.event(1, uiui::PointerPhase::Moved, 120, 100, 1.1);
    f.event(1, uiui::PointerPhase::Ended, 120, 100, 1.2);
    require(states.empty(), "Pan ignored its failure requirement");
    f.dispatcher->update(1.6);
    require(
        states == std::vector{uiui::GestureState::Began, uiui::GestureState::Ended},
        "Pending pan lost its terminal event"
    );
    require(pan->translation().x == 0, "Admitted pan did not reset translation after waiting");
}

void inputFilteringAndHover() {
    Fixture f;
    auto hover = std::make_shared<uiui::HoverGestureRecognizer>();
    f.control->addGestureRecognizer(hover);
    std::vector<uiui::GestureState> states;
    std::optional<ipr::Point> endLocation;
    const auto hoverTarget = uiui::testing::addAction(hover, [&](auto recognizer) {
        states.push_back(recognizer->state());
        if (recognizer->state() == uiui::GestureState::Ended) {
            endLocation = recognizer->locationInView();
        }
        if (recognizer->state() == uiui::GestureState::Began) {
            f.dispatcher->dispatchHover({{120, 120}, false});
        }
    });
    f.dispatcher->dispatchHover({{100, 100}, false});
    f.dispatcher->dispatchHover({{120, 120}, true});
    require(
        states ==
            std::vector{uiui::GestureState::Began, uiui::GestureState::Changed, uiui::GestureState::Ended},
        "Hover reentrancy or lifecycle failed"
    );
    require(
        hover->numberOfTouches() == 0 && endLocation && endLocation->x == 0 && endLocation->y == 0,
        "Hover contaminated touch tracking"
    );
    auto press = std::make_shared<uiui::LongPressGestureRecognizer>();
    press->setMinimumPressDuration(0);
    press->setAllowedPointerKinds({uiui::PointerKind::Pen});
    f.control->addGestureRecognizer(press);
    f.tap(1, 1);
    require(press->state() == uiui::GestureState::Possible, "Pointer kind filter failed");
    uiui::testing::sendTouch(
        f.dispatcher, {2, uiui::PointerPhase::Began, {100, 100}, 2, uiui::PointerKind::Pen}
    );
    require(
        press->state() == uiui::GestureState::Began && press->numberOfTouches() == 1, "Pen admission failed"
    );
    int cancelled = 0;
    const auto pressTarget = uiui::testing::addAction(press, [&](auto recognizer) {
        if (recognizer->state() == uiui::GestureState::Cancelled) {
            ++cancelled;
        }
    });
    press->setEnabled(false);
    require(cancelled == 1, "Disabling an active recognizer did not cancel immediately");
    f.dispatcher->update(2.1);
    require(cancelled == 1, "Disabled recognizer cancelled twice");
}

void hostQualifiedEdge() {
    Fixture f;
    auto edge = std::make_shared<uiui::ScreenEdgePanGestureRecognizer>();
    edge->setEdges(uiui::ScreenEdge::Left);
    f.root->addGestureRecognizer(edge);
    f.event(1, uiui::PointerPhase::Began, 0, 100, 1);
    f.event(1, uiui::PointerPhase::Moved, 40, 100, 1.1);
    f.event(1, uiui::PointerPhase::Ended, 40, 100, 1.2);
    require(edge->state() == uiui::GestureState::Possible, "Coordinates invented edge eligibility");
    uiui::PointerEvent input{2, uiui::PointerPhase::Began, {0, 100}, 2};
    input.screenEdge = {uiui::ScreenEdge::Left, true};
    uiui::testing::sendTouch(f.dispatcher, input);
    input.phase = uiui::PointerPhase::Moved;
    input.location.x = 30;
    input.timestamp = 2.1;
    uiui::testing::sendTouch(f.dispatcher, input);
    require(edge->state() == uiui::GestureState::Began, "Qualified edge failed pan admission");
    f.dispatcher->cancelAllPointers();
}

void callbackLifetime() {
    Fixture f;
    auto tap = std::make_shared<uiui::TapGestureRecognizer>();
    std::weak_ptr<uiui::GestureRecognizer> weak = tap;
    const auto tapTarget =
        uiui::testing::addAction(tap, [](auto sender) { sender->view()->removeGestureRecognizer(sender); });
    f.control->addGestureRecognizer(tap);
    tap.reset();
    f.tap(1, 1);
    require(
        weak.expired() && f.clicks == 0,
        "Removing recognized gesture from its action leaked or activated control"
    );
    auto twice = std::make_shared<uiui::TapGestureRecognizer>(2);
    f.control->addGestureRecognizer(twice);
    f.tap(2, 2);
    require(f.clicks == 0 && f.control->isHighlighted(), "The double tap did not delay the first tap's end");
    twice->setEnabled(false);
    f.dispatcher->update(2.1);
    require(f.clicks == 1 && !f.control->isHighlighted(), "The released end did not reach the control");
    f.dispatcher->cancelAllPointers();
    require(f.clicks == 1 && !f.control->isHighlighted(), "Host cancellation replayed a control activation");
}

void desktopInput() {
    Fixture f;
    auto pan = std::make_shared<uiui::PanGestureRecognizer>();
    f.control->addGestureRecognizer(pan);
    f.dispatcher->dispatchScroll(uiui::testing::wheelScroll({100, 100}, {0, 20}, 1, uiui::InputPhase::Began));
    f.dispatcher->dispatchScroll(uiui::testing::wheelScroll({100, 100}, {}, 1, uiui::InputPhase::Ended));
    require(pan->state() == uiui::GestureState::Possible, "Scroll opted in by default");
    pan->setAllowedScrollTypesMask(uiui::ScrollTypeMask::All);
    int actions = 0;
    uiui::GestureState last = uiui::GestureState::Possible;
    double translation = 0;
    const auto panTarget = uiui::testing::addAction(pan, [&](auto) {
        ++actions;
        last = pan->state();
        translation = pan->translation().y;
    });
    // A discrete scroll begins with its first event, its hysteresis scaled by 0.0001.
    f.dispatcher->dispatchScroll(
        uiui::testing::wheelScroll({100, 100}, {0, 20}, 1.5, uiui::InputPhase::Began)
    );
    f.dispatcher->dispatchScroll(uiui::testing::wheelScroll({100, 100}, {}, 1.6, uiui::InputPhase::Ended));
    require(
        last == uiui::GestureState::Ended && actions == 2 && std::abs(translation - 19.999) < 1e-9,
        "Discrete wheel lifecycle incorrect"
    );
    // A continuous scroll's Began only places the pan; it begins past its 10-point hysteresis.
    f.dispatcher->dispatchScroll(uiui::testing::trackpadScroll({100, 100}, {}, 2, uiui::InputPhase::Began));
    f.dispatcher->dispatchScroll(
        uiui::testing::trackpadScroll({100, 100}, {0, 20}, 2.1, uiui::InputPhase::Changed)
    );
    f.dispatcher->dispatchScroll(uiui::testing::trackpadScroll({100, 100}, {}, 2.1, uiui::InputPhase::Ended));
    require(last == uiui::GestureState::Ended && translation == 10, "Continuous wheel lifecycle incorrect");
    uiui::testing::sendTouch(
        f.dispatcher, {9, uiui::PointerPhase::Began, {100, 100}, 3, uiui::PointerKind::Mouse, 2}
    );
    uiui::testing::sendTouch(
        f.dispatcher, {9, uiui::PointerPhase::Ended, {100, 100}, 3.1, uiui::PointerKind::Mouse, 0}
    );
    require(f.clicks == 0, "Secondary mouse button activated control");
    auto pinch = std::make_shared<uiui::PinchGestureRecognizer>();
    f.control->addGestureRecognizer(pinch);
    double scale = 0;
    const auto pinchTarget = uiui::testing::addAction(pinch, [&](auto) {
        last = pinch->state();
        scale = pinch->scale();
    });
    f.dispatcher->dispatchTransform(
        uiui::testing::pinchTransform({100, 100}, 0.2, 4, uiui::InputPhase::Began)
    );
    f.dispatcher->dispatchTransform(
        uiui::testing::pinchTransform({100, 100}, 0, 4.05, uiui::InputPhase::Changed)
    );
    f.dispatcher->dispatchTransform(
        uiui::testing::pinchTransform({100, 100}, 0, 4.1, uiui::InputPhase::Ended)
    );
    require(
        last == uiui::GestureState::Ended && std::abs(scale - 1.2) < 1e-12, "Native magnification not mapped"
    );
}
} // namespace

// The last velocity sample blended 0.2: 0.8 with the one before it.
// _centroidMovedTo:atTime:affectingTranslation: makes a sample only for a later time, a sample shorter
// than a millisecond has no velocity, and setTranslation:inView: keeps the samples.
void panVelocitySamples() {
    Fixture f;
    auto pan = std::make_shared<uiui::PanGestureRecognizer>();
    f.root->addGestureRecognizer(pan);
    const auto velocity = [&] { return pan->velocityInView(f.root).value_or(ipr::Point{}).x; };
    const auto close = [](double a, double b) { return std::abs(a - b) < 1e-6; };
    f.event(1, uiui::PointerPhase::Began, 100, 100, 1);
    f.event(1, uiui::PointerPhase::Moved, 110, 100, 1.02);
    require(close(velocity(), 500), "The first sample is the velocity");
    f.event(1, uiui::PointerPhase::Moved, 130, 100, 1.03);
    require(close(velocity(), .2 * 2000 + .8 * 500), "The velocity does not blend the last two samples");
    pan->setTranslation({});
    require(close(velocity(), .2 * 2000 + .8 * 500), "Setting the translation cleared the velocity samples");
    f.event(1, uiui::PointerPhase::Moved, 135, 100, 1.0305);
    require(close(velocity(), .8 * 2000), "A sample shorter than a millisecond has velocity");
    f.event(1, uiui::PointerPhase::Moved, 145, 100, 1.0405);
    require(close(velocity(), .2 * 1000), "The short sample did not count as no velocity");
    f.event(1, uiui::PointerPhase::Moved, 150, 100, 1.0405);
    require(close(velocity(), .2 * 1000), "A movement at the same time made a sample");
    require(close(pan->translation().x, 20), "The movements after setting the translation were lost");
    f.event(1, uiui::PointerPhase::Ended, 150, 100, 1.2);
}

int main() {
    try {
        precedingTapRequiresAnotherHold();
        inputFilteringAndHover();
        hostQualifiedEdge();
        contactLifecycleAndSetters();
        pendingContinuousAdmission();
        recognitionAndCancellation();
        panVelocitySamples();
        failureDependencies();
        targetActions();
        recognizerName();
        aliasedTargetsAreDistinct();
        buttonMaskAndModifierFlags();
        touchedViewsVetoRecognition();
        dynamicRequirements();
        delayAndTimer();
        simultaneousAndLifetime();
        desktopInput();
        callbackLifetime();
        branchAndNativeCancellation();
        std::cout << "Gesture tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
