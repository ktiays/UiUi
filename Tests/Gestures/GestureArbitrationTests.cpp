//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//


#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Gestures/HoverGestureRecognizer/HoverGestureRecognizer.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Gestures/PinchGestureRecognizer/PinchGestureRecognizer.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include <algorithm>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
#include "Tests/Support/ScrollInput.h"
#include "Tests/Support/TouchInput.h"
#include "Tests/Support/GestureActions.h"

namespace {
using uiui::GestureState;
using uiui::PointerPhase;

void require(bool value, const char *message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

bool recognizing(GestureState state) {
    return state == GestureState::Began || state == GestureState::Changed;
}

// A recognizer whose transitions are scripted by the test. It sets no state on its own.
struct Probe : uiui::GestureRecognizer {
    std::function<void(Probe &, PointerPhase)> script;
    std::function<bool(const uiui::GestureRecognizer &)> requiresFailure;
    std::map<const uiui::GestureRecognizer *, int> dynamicQueries;
    std::vector<GestureState> actions;
    int began = 0;
    int moved = 0;
    int ended = 0;
    int cancelled = 0;
    int resets = 0;
    int requests = 0;
    int unblocks = 0;
    bool preventable = true;
    bool cancellable = false;

    // The probe's own target records its actions; the probe owns it, so it lives as long as the probe.
    std::shared_ptr<uiui::testing::ActionTarget> recorder =
        std::make_shared<uiui::testing::ActionTarget>([this](auto recognizer) {
            actions.push_back(recognizer->state());
        });

    Probe() {
        addTarget(recorder, &uiui::testing::ActionTarget::perform);
    }

    void request(GestureState state) {
        ++requests;
        setState(state);
    }

    void touchesBegan(const uiui::Touches &, const uiui::Event &) override {
        ++began;
        if (script) {
            script(*this, PointerPhase::Began);
        }
    }

    void touchesMoved(const uiui::Touches &, const uiui::Event &) override {
        ++moved;
        if (script) {
            script(*this, PointerPhase::Moved);
        }
    }

    void touchesEnded(const uiui::Touches &, const uiui::Event &) override {
        ++ended;
        if (script) {
            script(*this, PointerPhase::Ended);
        }
    }

    void touchesCancelled(const uiui::Touches &, const uiui::Event &) override {
        ++cancelled;
    }

    void reset() override {
        ++resets;
    }

    bool canBePreventedBy(const std::shared_ptr<uiui::GestureRecognizer> &) const override {
        return preventable;
    }

    bool canBeCancelledBy(const std::shared_ptr<uiui::GestureRecognizer> &) const override {
        return cancellable;
    }

    bool needsDynamicFailureRequirementForGestureRecognizer(const uiui::GestureRecognizer &other) override {
        ++dynamicQueries[&other];
        return requiresFailure && requiresFailure(other);
    }

    void willBeginAfterSatisfyingFailureRequirements() override {
        ++unblocks;
    }
};

struct CountingPan : uiui::PanGestureRecognizer {
    int resets = 0;
    int touchesReceived = 0;

    void reset() override {
        ++resets;
        uiui::PanGestureRecognizer::reset();
    }

    void pointerEvent(const uiui::PointerEvent &event) override {
        ++touchesReceived;
        uiui::PanGestureRecognizer::pointerEvent(event);
    }
};

// Begins at its first movement.
void beginOnFirstMove(Probe &probe, PointerPhase phase) {
    if (phase == PointerPhase::Moved && probe.state() == GestureState::Possible) {
        probe.request(GestureState::Began);
    }
}

struct Simultaneous : uiui::GestureRecognizerDelegate {
    bool
    shouldRecognizeSimultaneously(const uiui::GestureRecognizer &, const uiui::GestureRecognizer &) override {
        return true;
    }
};

// Declines the touches hit-tested into `declined`.
struct Declining : uiui::GestureRecognizerDelegate {
    std::shared_ptr<uiui::View> declined;
    std::vector<uint64_t> declinedTouches;

    bool shouldReceiveTouch(const uiui::GestureRecognizer &, const uiui::Touch &touch) override {
        return touch.view() != declined &&
               std::find(declinedTouches.begin(), declinedTouches.end(), touch.identifier()) ==
                   declinedTouches.end();
    }
};

struct ShouldBegin : uiui::GestureRecognizerDelegate {
    int asked = 0;
    bool allows = true;

    bool gestureRecognizerShouldBegin(const uiui::GestureRecognizer &) override {
        ++asked;
        return allows;
    }
};

struct Scene {
    std::shared_ptr<uiui::View> root = std::make_shared<uiui::View>();
    std::shared_ptr<uiui::EventDispatcher> dispatcher;
    double time = 1;

    Scene() {
        root->setFrame({0, 0, 400, 400});
        dispatcher = uiui::EventDispatcher::create(root);
    }

    std::shared_ptr<uiui::View> add(const std::shared_ptr<uiui::View> &parent, ipr::Rect frame) {
        auto view = std::make_shared<uiui::View>();
        view->setFrame(frame);
        parent->addSubview(view);
        return view;
    }

    template <typename Recognizer = Probe>
    std::shared_ptr<Recognizer> attach(const std::shared_ptr<uiui::View> &view) {
        auto recognizer = std::make_shared<Recognizer>();
        view->addGestureRecognizer(recognizer);
        return recognizer;
    }

    void touch(uint64_t identifier, PointerPhase phase, double x, double y) {
        uiui::testing::sendTouch(
            dispatcher, {identifier, phase, {x, y}, time += .01, uiui::PointerKind::Touch}
        );
    }

    void update() {
        dispatcher->update(time += .01);
    }
};

// 1. A recognizer that recognizes excludes a possible competitor on an ancestor sharing the touch without
// setState: the competitor reads Failed, sends no action, receives no cancellation and no further touches,
// and stays Failed until its failure subgraph settles.
void exclusionWithoutSetState() {
    Scene s;
    const auto parent = s.add(s.root, {0, 0, 400, 400});
    const auto child = s.add(parent, {100, 100, 100, 100});
    const auto competitor = s.attach(parent);
    const auto dependent = s.attach(parent);
    dependent->preventable = false;
    dependent->requireFailureOf(competitor);
    const auto winner = s.attach(child);
    winner->script = beginOnFirstMove;
    auto stateAtAction = GestureState::Possible;
    const auto winnerTarget =
        uiui::testing::addAction(winner, [&](auto) { stateAtAction = competitor->state(); });
    s.touch(1, PointerPhase::Began, 150, 150);
    s.touch(1, PointerPhase::Moved, 160, 150);
    require(
        stateAtAction == GestureState::Failed, "1: the competitor was not failed before the winner's action"
    );
    require(competitor->state() == GestureState::Failed, "1: the excluded competitor did not read Failed");
    require(
        competitor->actions.empty() && competitor->cancelled == 0 && competitor->requests == 0,
        "1: the excluded competitor sent an action, was cancelled or set a state"
    );
    const int moves = competitor->moved;
    s.touch(1, PointerPhase::Moved, 170, 150);
    require(competitor->moved == moves, "1: the excluded competitor received another touch");
    require(
        competitor->state() == GestureState::Failed && competitor->resets == 0,
        "1: the competitor reset before its failure subgraph settled"
    );
    dependent->request(GestureState::Failed);
    s.update();
    require(
        competitor->state() == GestureState::Possible && competitor->resets == 1 && dependent->resets == 1,
        "1: the settled failure subgraph did not reset"
    );
    s.touch(1, PointerPhase::Ended, 170, 150);
}

// 2. A recognizer that fails while its touch is down resets at once and is offered the next touch.
void failedRecognizerIsOfferedTheNextTouch() {
    Scene s;
    const auto first = s.add(s.root, {0, 0, 200, 400});
    const auto second = s.add(s.root, {200, 0, 200, 400});
    const auto a = s.attach(first);
    const auto b = s.attach(second);
    b->script = beginOnFirstMove;
    a->script = [](Probe &probe, PointerPhase phase) {
        if (phase == PointerPhase::Moved) {
            probe.request(GestureState::Failed);
        }
    };
    s.touch(1, PointerPhase::Began, 50, 100);
    s.touch(2, PointerPhase::Began, 300, 100);
    s.touch(2, PointerPhase::Moved, 310, 100);
    require(recognizing(b->state()), "2: the second recognizer did not begin");
    s.touch(1, PointerPhase::Moved, 60, 100);
    require(
        a->resets == 1 && a->state() == GestureState::Possible,
        "2: the failed recognizer did not reset at once"
    );
    a->script = beginOnFirstMove;
    s.touch(3, PointerPhase::Began, 60, 120);
    require(a->began == 2, "2: the reset recognizer was not offered the next touch");
    s.touch(3, PointerPhase::Moved, 70, 120);
    require(a->actions == std::vector{GestureState::Began}, "2: the reset recognizer could not begin");
    require(recognizing(b->state()), "2: the other recognizer was disturbed");
}

// 3. An active recognizer is not cancelled by default when another begins; with canBeCancelledBy the
// activation excludes it, which reads Cancelled without cancelling its touches.
void activeRecognizersAreNotCancelledByDefault() {
    for (const bool cancellable : {false, true}) {
        Scene s;
        const auto view = s.add(s.root, {0, 0, 400, 400});
        const auto a = s.attach(view);
        const auto b = s.attach(view);
        const auto delegate = std::make_shared<Simultaneous>();
        a->setDelegate(delegate);
        a->cancellable = cancellable;
        a->script = beginOnFirstMove;
        b->script = [](Probe &probe, PointerPhase phase) {
            if (phase == PointerPhase::Moved && probe.moved == 2) {
                probe.request(GestureState::Began);
            }
        };
        auto stateAtBegan = GestureState::Possible;
        const auto bTarget = uiui::testing::addAction(b, [&](auto) { stateAtBegan = a->state(); });
        s.touch(1, PointerPhase::Began, 100, 100);
        s.touch(1, PointerPhase::Moved, 110, 100);
        s.touch(1, PointerPhase::Moved, 120, 100);
        require(recognizing(b->state()), "3: the second recognizer did not begin");
        const auto cancellations = std::count(a->actions.begin(), a->actions.end(), GestureState::Cancelled);
        if (!cancellable) {
            require(recognizing(a->state()) && cancellations == 0, "3: an active recognizer was cancelled");
        } else {
            // The excluded recognizer has no failure relations, so it resets in the same update.
            require(
                stateAtBegan == GestureState::Cancelled, "3: the cancellable recognizer was not excluded"
            );
            require(a->cancelled == 0, "3: exclusion cancelled the recognizer's touches");
            require(
                cancellations == 1, "3: the excluded active recognizer did not send one Cancelled action"
            );
        }
        s.touch(1, PointerPhase::Ended, 120, 100);
    }
}

// 4. Either delegate allowing simultaneous recognition leaves both recognizers active.
void simultaneousDelegate() {
    for (const bool first : {true, false}) {
        Scene s;
        const auto view = s.add(s.root, {0, 0, 400, 400});
        const auto a = s.attach(view);
        const auto b = s.attach(view);
        const auto delegate = std::make_shared<Simultaneous>();
        (first ? a : b)->setDelegate(delegate);
        a->script = beginOnFirstMove;
        b->script = [](Probe &probe, PointerPhase phase) {
            if (phase == PointerPhase::Moved && probe.moved == 2) {
                probe.request(GestureState::Began);
            }
        };
        s.touch(1, PointerPhase::Began, 100, 100);
        s.touch(1, PointerPhase::Moved, 110, 100);
        s.touch(1, PointerPhase::Moved, 120, 100);
        require(
            recognizing(a->state()) && recognizing(b->state()), "4: a simultaneous pair did not stay active"
        );
        s.touch(1, PointerPhase::Ended, 120, 100);
    }
}

// 5. A recognizer blocked by a failure requirement excludes its competitors, except its requirements,
// unless it cannot exclude with active requirements.
void blockedRecognizerExcludes() {
    for (const bool canExclude : {true, false}) {
        Scene s;
        const auto view = s.add(s.root, {0, 0, 400, 400});
        const auto a = s.attach(view);
        const auto b = s.attach(view);
        const auto c = s.attach(view);
        a->requireFailureOf(c);
        a->setCanExcludeWithActiveRequirements(canExclude);
        a->script = beginOnFirstMove;
        s.touch(1, PointerPhase::Began, 100, 100);
        s.touch(1, PointerPhase::Moved, 110, 100);
        require(
            a->actions.empty() && a->state() == GestureState::Began && a->hasUnmetFailureRequirements(),
            "5: the recognizer did not wait for its requirement"
        );
        require(c->resets == 0 && c->state() == GestureState::Possible, "5: the requirement was excluded");
        if (canExclude) {
            require(b->resets == 1, "5: the blocked recognizer did not exclude its competitor");
        } else {
            require(b->resets == 0, "5: a recognizer that cannot exclude with requirements excluded");
            c->request(GestureState::Failed);
            s.update();
            require(a->actions == std::vector{GestureState::Began}, "5: the recognizer did not unblock");
            require(b->resets == 1, "5: the unblocked recognizer did not exclude its competitor");
        }
        s.touch(1, PointerPhase::Ended, 110, 100);
    }
}

// 6. A requirement that ends fails its dependent; one that fails unblocks it, which reports
// willBeginAfterSatisfyingFailureRequirements once and then its queued phases in order.
void failurePropagation() {
    Scene s;
    const auto view = s.add(s.root, {0, 0, 400, 400});
    const auto a = s.attach(view);
    const auto c = s.attach(view);
    a->preventable = false;
    a->requireFailureOf(c);
    a->script = beginOnFirstMove;
    c->script = [](Probe &probe, PointerPhase phase) {
        if (phase == PointerPhase::Moved && probe.moved == 2) {
            probe.request(GestureState::Ended);
        }
    };
    s.touch(1, PointerPhase::Began, 100, 100);
    s.touch(1, PointerPhase::Moved, 110, 100);
    require(a->actions.empty(), "6: the dependent did not wait");
    s.touch(1, PointerPhase::Moved, 120, 100);
    require(
        a->actions.empty() && a->unblocks == 0 && a->resets == 1,
        "6: an ended requirement did not fail its dependent"
    );
    s.touch(1, PointerPhase::Ended, 120, 100);

    c->script = nullptr;
    a->script = [](Probe &probe, PointerPhase phase) {
        beginOnFirstMove(probe, phase);
        if (phase == PointerPhase::Ended) {
            probe.request(GestureState::Ended);
        }
    };
    s.touch(2, PointerPhase::Began, 100, 100);
    s.touch(2, PointerPhase::Moved, 110, 100);
    s.touch(2, PointerPhase::Ended, 110, 100);
    require(
        a->state() == GestureState::Ended, "6: a blocked recognizer did not read its latest requested phase"
    );
    c->request(GestureState::Failed);
    s.update();
    require(a->unblocks == 1, "6: willBeginAfterSatisfyingFailureRequirements was not called once");
    require(
        a->actions == std::vector{GestureState::Began, GestureState::Ended},
        "6: the unblocked recognizer did not report its queued phases in order"
    );
}

// 7. A requirement that is not tracking (idle) never blocks, even when globally scoped.
void idleRequirementDoesNotBlock() {
    Scene s;
    const auto first = s.add(s.root, {0, 0, 200, 400});
    const auto second = s.add(s.root, {200, 0, 200, 400});
    const auto a = s.attach(first);
    const auto c = s.attach(second);
    c->setGloballyScoped(true);
    a->requireFailureOf(c);
    a->script = beginOnFirstMove;
    s.touch(1, PointerPhase::Began, 100, 100);
    s.touch(1, PointerPhase::Moved, 110, 100);
    require(a->actions == std::vector{GestureState::Began}, "7: an idle requirement blocked");
    s.touch(1, PointerPhase::Ended, 110, 100);
}

// 8. shouldBegin is asked inside setState, before any requirement can block; a refusal fails at once.
void shouldBeginTiming() {
    for (const bool allows : {true, false}) {
        Scene s;
        const auto view = s.add(s.root, {0, 0, 400, 400});
        const auto a = s.attach(view);
        const auto c = s.attach(view);
        a->requireFailureOf(c);
        const auto delegate = std::make_shared<ShouldBegin>();
        delegate->allows = allows;
        a->setDelegate(delegate);
        int askedInside = -1;
        auto stateInside = GestureState::Possible;
        a->script = [&](Probe &probe, PointerPhase phase) {
            if (phase == PointerPhase::Moved && probe.moved == 1) {
                probe.request(GestureState::Began);
                askedInside = delegate->asked;
                stateInside = probe.state();
            }
        };
        s.touch(1, PointerPhase::Began, 100, 100);
        s.touch(1, PointerPhase::Moved, 110, 100);
        require(askedInside == 1, "8: shouldBegin was not asked inside setState");
        if (allows) {
            require(stateInside == GestureState::Began && a->hasUnmetFailureRequirements(), "8: not blocked");
        } else {
            require(stateInside == GestureState::Failed, "8: a refusal did not fail the recognizer at once");
            // It fails instead of waiting; it resets with its failure subgraph, once the requirement settles.
            require(
                a->actions.empty() && a->state() == GestureState::Failed && a->resets == 0,
                "8: the refused recognizer waited"
            );
        }
        s.touch(1, PointerPhase::Ended, 110, 100);
    }
}

// 9. Removing the requirement a recognizer is blocked on unblocks it in the same update; removing it after
// the requirement ended fails the recognizer.
void removeFailureRequirement() {
    Scene s;
    const auto view = s.add(s.root, {0, 0, 400, 400});
    const auto a = s.attach(view);
    const auto c = s.attach(view);
    a->preventable = false;
    a->requireFailureOf(c);
    a->script = [](Probe &probe, PointerPhase phase) {
        beginOnFirstMove(probe, phase);
        if (phase == PointerPhase::Ended) {
            probe.request(GestureState::Ended);
        }
    };
    std::weak_ptr<Probe> weakA = a;
    c->script = [&](Probe &probe, PointerPhase phase) {
        if (phase == PointerPhase::Moved && probe.moved == 2) {
            weakA.lock()->removeFailureRequirement(c);
        }
        if (phase == PointerPhase::Ended) {
            probe.request(GestureState::Failed);
        }
    };
    s.touch(1, PointerPhase::Began, 100, 100);
    s.touch(1, PointerPhase::Moved, 110, 100);
    require(a->actions.empty() && a->hasUnmetFailureRequirements(), "9: the recognizer was not blocked");
    s.touch(1, PointerPhase::Moved, 120, 100);
    require(
        a->actions == std::vector{GestureState::Began} && a->unblocks == 1,
        "9: removing the requirement did not unblock the recognizer in the same update"
    );
    s.touch(1, PointerPhase::Ended, 120, 100);
    require(a->resets == 1 && c->resets == 1, "9: the first sequence did not reset");

    // C requests Ended, then the requirement is removed in the same callback, before the update processes
    // C's phase: the removal propagates C's latest phase (ended) to A at once, failing A.
    a->actions.clear();
    a->requireFailureOf(c);
    auto stateAfterRemoval = GestureState::Possible;
    c->script = [&](Probe &probe, PointerPhase phase) {
        if (phase == PointerPhase::Moved && probe.moved == 4) {
            probe.request(GestureState::Ended);
            weakA.lock()->removeFailureRequirement(c);
            stateAfterRemoval = weakA.lock()->state();
        }
    };
    s.touch(2, PointerPhase::Began, 100, 100);
    s.touch(2, PointerPhase::Moved, 110, 100);
    require(
        a->actions.empty() && a->hasUnmetFailureRequirements(), "9: the recognizer was not blocked again"
    );
    s.touch(2, PointerPhase::Moved, 120, 100);
    require(
        stateAfterRemoval == GestureState::Failed,
        "9: removing an ended requirement did not fail the recognizer"
    );
    require(
        a->actions.empty() && a->unblocks == 1 && a->resets == 2 && a->state() == GestureState::Possible,
        "9: the recognizer failed by the removal sent an action or did not reset"
    );
    s.touch(2, PointerPhase::Ended, 120, 100);
}

// 10. A failed recognizer waits to reset until its failure subgraph settles; then both reset together.
void resetWaitsForTheSubgraph() {
    Scene s;
    const auto view = s.add(s.root, {0, 0, 400, 400});
    const auto a = s.attach(view);
    const auto b = s.attach(view);
    a->requireFailureOf(b);
    a->script = [](Probe &probe, PointerPhase phase) {
        if (phase == PointerPhase::Moved) {
            probe.request(GestureState::Failed);
        }
    };
    s.touch(1, PointerPhase::Began, 100, 100);
    s.touch(1, PointerPhase::Moved, 110, 100);
    require(
        a->state() == GestureState::Failed && a->resets == 0, "10: the recognizer reset before its subgraph"
    );
    b->request(GestureState::Failed);
    s.update();
    require(a->resets == 1 && b->resets == 1, "10: the settled subgraph did not reset together");
    s.touch(1, PointerPhase::Ended, 110, 100);
}

// 11. Dynamic failure requirements are asked when a recognizer joins, against every attached recognizer on
// its branch, and not again until it resets.
void dynamicRequirementsAskedOncePerAttachment() {
    Scene s;
    const auto parent = s.add(s.root, {0, 0, 400, 400});
    const auto child = s.add(parent, {0, 0, 100, 100});
    const auto x = s.attach(parent);
    const auto z = s.attach(parent);
    const auto declining = std::make_shared<Declining>();
    declining->declinedTouches = {2, 3};
    z->setDelegate(declining);
    const auto a = s.attach(child);
    s.touch(1, PointerPhase::Began, 300, 300);
    s.touch(1, PointerPhase::Ended, 300, 300);
    require(a->dynamicQueries.empty(), "11: a recognizer off the touch was asked");
    s.touch(2, PointerPhase::Began, 50, 50);
    require(
        a->dynamicQueries[x.get()] == 1 && a->dynamicQueries[z.get()] == 1,
        "11: the joining recognizer was not asked once against every attached recognizer"
    );
    s.touch(2, PointerPhase::Moved, 60, 50);
    s.touch(2, PointerPhase::Moved, 70, 50);
    require(
        a->dynamicQueries[x.get()] == 1 && a->dynamicQueries[z.get()] == 1,
        "11: the requirement was asked again"
    );
    a->request(GestureState::Failed);
    s.update();
    require(a->resets == 1, "11: the recognizer did not reset");
    s.touch(2, PointerPhase::Ended, 70, 50);
    s.touch(3, PointerPhase::Began, 50, 50);
    require(a->dynamicQueries[x.get()] == 2, "11: the requirement was not asked again after the reset");
    s.touch(3, PointerPhase::Ended, 50, 50);
}

// 12. Mutually excluding recognizers activating in one update: the deeper container wins, and on one view
// the later-added recognizer.
void cycleTieBreak() {
    {
        Scene s;
        const auto parent = s.add(s.root, {0, 0, 400, 400});
        const auto child = s.add(parent, {100, 100, 100, 100});
        const auto outer = s.attach(parent);
        const auto inner = s.attach(child);
        outer->script = beginOnFirstMove;
        inner->script = beginOnFirstMove;
        s.touch(1, PointerPhase::Began, 150, 150);
        s.touch(1, PointerPhase::Moved, 160, 150);
        require(
            outer->actions.empty() && inner->actions == std::vector{GestureState::Began},
            "12: the child's recognizer did not win"
        );
        s.touch(1, PointerPhase::Ended, 160, 150);
    }
    {
        Scene s;
        const auto view = s.add(s.root, {0, 0, 400, 400});
        const auto earlier = s.attach(view);
        const auto later = s.attach(view);
        earlier->script = beginOnFirstMove;
        later->script = beginOnFirstMove;
        require(later->depthFirstCompare(*earlier) == 1, "12: the later recognizer is not deeper");
        s.touch(1, PointerPhase::Began, 150, 150);
        s.touch(1, PointerPhase::Moved, 160, 150);
        require(
            earlier->actions.empty() && later->actions == std::vector{GestureState::Began},
            "12: the later-added recognizer did not win"
        );
        s.touch(1, PointerPhase::Ended, 160, 150);
    }
}

void sameBranch() {
    for (const bool global : {false, true}) {
        for (const bool dynamic : {false, true}) {
            Scene s;
            const auto first = s.add(s.root, {0, 0, 200, 400});
            const auto second = s.add(s.root, {200, 0, 200, 400});
            const auto a = s.attach(first);
            const auto c = s.attach(second);
            a->setGloballyScoped(global);
            if (dynamic) {
                a->requiresFailure = [&](const uiui::GestureRecognizer &other) { return &other == c.get(); };
            } else {
                a->requireFailureOf(c);
            }
            a->script = [](Probe &probe, PointerPhase phase) {
                if (phase == PointerPhase::Ended) {
                    probe.request(GestureState::Ended);
                }
            };
            s.touch(1, PointerPhase::Began, 300, 100);
            s.touch(2, PointerPhase::Began, 100, 100);
            s.touch(2, PointerPhase::Ended, 100, 100);
            if (dynamic) {
                require(
                    a->dynamicQueries[c.get()] == (global ? 1 : 0),
                    "13: the dynamic question was asked for a sibling pair, or not for a global one"
                );
            }
            if (!global) {
                require(
                    a->actions == std::vector{GestureState::Ended}, "13: a sibling requirement took effect"
                );
            } else {
                require(a->actions.empty(), "13: a globally scoped requirement had no effect");
                c->request(GestureState::Failed);
                s.update();
                require(
                    a->actions == std::vector{GestureState::Ended},
                    "13: the global requirement did not resolve"
                );
            }
            s.touch(1, PointerPhase::Ended, 300, 100);
        }
    }
    for (const bool global : {false, true}) {
        Scene s;
        const auto first = s.add(s.root, {0, 0, 200, 400});
        const auto second = s.add(s.root, {200, 0, 200, 400});
        const auto left = s.attach<uiui::PanGestureRecognizer>(first);
        const auto right = s.attach<uiui::PanGestureRecognizer>(second);
        left->setGloballyScoped(global);
        std::vector<GestureState> leftStates;
        std::vector<GestureState> rightStates;
        const auto leftTarget = uiui::testing::addAction(left, [&](auto recognizer) {
            leftStates.push_back(recognizer->state());
        });
        const auto rightTarget = uiui::testing::addAction(right, [&](auto recognizer) {
            rightStates.push_back(recognizer->state());
        });
        s.touch(1, PointerPhase::Began, 50, 100);
        for (int step = 1; step <= 5; ++step) {
            s.touch(1, PointerPhase::Moved, 50 + step * 6, 100);
        }
        s.touch(2, PointerPhase::Began, 250, 100);
        for (int step = 1; step <= 5; ++step) {
            s.touch(1, PointerPhase::Moved, 80 + step * 6, 100);
            s.touch(2, PointerPhase::Moved, 250 + step * 6, 100);
        }
        s.touch(1, PointerPhase::Ended, 110, 100);
        s.touch(2, PointerPhase::Moved, 300, 100);
        s.touch(2, PointerPhase::Moved, 330, 100);
        s.touch(2, PointerPhase::Ended, 330, 100);
        require(
            !leftStates.empty() && leftStates.front() == GestureState::Began,
            "13: the first pan did not begin"
        );
        if (!global) {
            require(
                !rightStates.empty() && rightStates.front() == GestureState::Began &&
                    std::count(rightStates.begin(), rightStates.end(), GestureState::Changed) >= 4,
                "13: sibling pans did not recognize simultaneously"
            );
        } else {
            require(rightStates.empty(), "13: a globally scoped active pan did not exclude its sibling");
        }
    }
}

// 14. Disabling a tracking recognizer fails it with a terminated reason: its touches are cancelled, it reads
// Cancelled if it had begun and Failed otherwise, and a Cancelled action follows only an earlier action.
void disableWhileTracking() {
    for (const bool begun : {true, false}) {
        Scene s;
        const auto view = s.add(s.root, {0, 0, 400, 400});
        const auto r = s.attach(view);
        if (begun) {
            r->script = beginOnFirstMove;
        }
        s.touch(1, PointerPhase::Began, 100, 100);
        s.touch(1, PointerPhase::Moved, 110, 100);
        r->setEnabled(false);
        require(r->cancelled == 1, "14: disabling did not cancel the recognizer's touches");
        if (begun) {
            require(
                r->state() == GestureState::Cancelled,
                "14: the disabled active recognizer did not read Cancelled"
            );
            require(
                r->actions == std::vector{GestureState::Began, GestureState::Cancelled},
                "14: the disabled active recognizer did not send one Cancelled action"
            );
        } else {
            require(
                r->state() == GestureState::Failed, "14: the disabled possible recognizer did not read Failed"
            );
            require(r->actions.empty(), "14: the disabled possible recognizer sent an action");
        }
        s.touch(1, PointerPhase::Moved, 120, 100);
        s.touch(1, PointerPhase::Ended, 120, 100);
        require(r->resets == 1, "14: the disabled recognizer did not reset");
    }
}

// 15. An active recognizer that receives a movement without setting a state sends one Changed action.
void changedWithoutSetState() {
    Scene s;
    const auto view = s.add(s.root, {0, 0, 400, 400});
    const auto r = s.attach(view);
    r->script = beginOnFirstMove;
    s.touch(1, PointerPhase::Began, 100, 100);
    s.touch(1, PointerPhase::Moved, 110, 100);
    s.touch(1, PointerPhase::Moved, 120, 100);
    s.touch(1, PointerPhase::Moved, 130, 100);
    require(
        r->actions == std::vector{GestureState::Began, GestureState::Changed, GestureState::Changed},
        "15: an active recognizer did not report one change per event"
    );
    require(r->requests == 1, "15: the recognizer set a state itself");
}

// 16. Container order: a descendant is deeper, siblings at a lower index are deeper, and windows of one
// scene are ordered by the scene's windows.
void containerOrder() {
    Scene s;
    const auto a = s.add(s.root, {0, 0, 100, 100});
    const auto b = s.add(s.root, {100, 0, 100, 100});
    const auto a1 = s.add(a, {0, 0, 50, 50});
    require(a1->compareGestureRecognizerContainer(*a) == 1, "16: a descendant is not deeper");
    require(a->compareGestureRecognizerContainer(*a1) == -1, "16: an ancestor is not shallower");
    require(a->compareGestureRecognizerContainer(*b) == 1, "16: the lower sibling index did not compare 1");
    require(
        b->compareGestureRecognizerContainer(*a) == -1, "16: the higher sibling index did not compare -1"
    );
    require(
        a1->compareGestureRecognizerContainer(*b) == 1, "16: the common ancestor's children were not used"
    );
    require(a->compareGestureRecognizerContainer(*a) == 0, "16: a container is not equal to itself");

    auto scene = std::make_shared<uiui::WindowScene>();
    auto first = std::make_shared<uiui::Window>();
    auto second = std::make_shared<uiui::Window>();
    scene->addWindow(first);
    scene->addWindow(second);
    auto inFirst = std::make_shared<uiui::View>();
    auto inSecond = std::make_shared<uiui::View>();
    first->addSubview(inFirst);
    second->addSubview(inSecond);
    const int expected = scene->windows().front() == first ? 1 : -1;
    require(
        inFirst->compareGestureRecognizerContainer(*inSecond) == expected &&
            inSecond->compareGestureRecognizerContainer(*inFirst) == -expected,
        "16: windows were not ordered by the scene's windows"
    );
    require(first->parentGestureRecognizerContainer() == nullptr, "16: a window has a parent container");
}

// Exclusion scope 1: an ancestor's recognizer that declines the descendant's touches is still excluded by
// the descendant's recognizer through the shared touches event.
void disjointAncestorExclusion() {
    Scene s;
    const auto parent = s.add(s.root, {0, 0, 400, 400});
    const auto child = s.add(parent, {100, 100, 100, 100});
    const auto hold = s.attach(parent);
    const auto declining = std::make_shared<Declining>();
    declining->declined = child;
    hold->setDelegate(declining);
    const auto tap = s.attach<uiui::TapGestureRecognizer>(child);
    auto holdStateAtTap = GestureState::Possible;
    const auto tapTarget = uiui::testing::addAction(tap, [&](auto) { holdStateAtTap = hold->state(); });
    s.touch(1, PointerPhase::Began, 300, 300);
    s.touch(2, PointerPhase::Began, 150, 150);
    s.touch(2, PointerPhase::Ended, 150, 150);
    require(holdStateAtTap == GestureState::Failed, "Scope 1: the ancestor's recognizer was not excluded");
    require(hold->began == 1, "Scope 1: the ancestor's recognizer received the declined touch");
    require(
        hold->actions.empty() && hold->cancelled == 0 && hold->resets == 1,
        "Scope 1: the excluded recognizer sent an action, was cancelled or did not reset"
    );
    s.touch(1, PointerPhase::Ended, 300, 300);
}

// Exclusion scope 2: an ancestor's active pan that declines the descendant's touches excludes the
// descendant's pan at the first event of its finger; that pan never recognizes in that touch.
void disjointAncestorPans() {
    Scene s;
    const auto parent = s.add(s.root, {0, 0, 400, 400});
    const auto child = s.add(parent, {100, 100, 100, 100});
    const auto outer = s.attach<uiui::PanGestureRecognizer>(parent);
    const auto declining = std::make_shared<Declining>();
    declining->declined = child;
    outer->setDelegate(declining);
    const auto inner = s.attach<CountingPan>(child);
    int innerActions = 0;
    const auto innerTarget = uiui::testing::addAction(inner, [&](auto) { ++innerActions; });
    s.touch(1, PointerPhase::Began, 300, 300);
    s.touch(1, PointerPhase::Moved, 330, 300);
    require(recognizing(outer->state()), "Scope 2: the ancestor's pan did not begin");
    s.touch(2, PointerPhase::Began, 150, 150);
    // Excluded at its first event: it has no failure relations, so it resets in that update and leaves the
    // touch.
    require(
        inner->touchesReceived == 1 && inner->resets == 1,
        "Scope 2: the descendant's pan did not fail at once"
    );
    s.touch(2, PointerPhase::Moved, 170, 150);
    require(inner->touchesReceived == 1, "Scope 2: the excluded pan received another touch");
    s.touch(1, PointerPhase::Ended, 330, 300);
    s.touch(2, PointerPhase::Moved, 190, 150);
    s.touch(2, PointerPhase::Moved, 199, 150);
    s.touch(2, PointerPhase::Ended, 199, 150);
    require(innerActions == 0, "Scope 2: the descendant's pan recognized");
}

// Exclusion scope 5 and 6: a recognizer whose touch has ended still tracks the touches event and is
// excluded by a later recognition (live q1f); the reset clears both tracked sets, and the next touch
// tracks only the event and that touch.
void endedTouchStaysTracked() {
    Scene s;
    const auto parent = s.add(s.root, {0, 0, 400, 400});
    const auto child = s.add(parent, {100, 100, 100, 100});
    const auto delayed = s.attach(child);
    const auto tap = s.attach<uiui::TapGestureRecognizer>(parent);
    const auto declining = std::make_shared<Declining>();
    declining->declined = child;
    tap->setDelegate(declining);
    auto delayedStateAtTap = GestureState::Possible;
    const auto tapTarget = uiui::testing::addAction(tap, [&](auto) { delayedStateAtTap = delayed->state(); });
    s.touch(1, PointerPhase::Began, 150, 150);
    s.touch(1, PointerPhase::Ended, 150, 150);
    require(
        delayed->state() == GestureState::Possible, "Scope 5: the delayed recognizer did not stay possible"
    );
    s.touch(2, PointerPhase::Began, 300, 300);
    s.touch(2, PointerPhase::Ended, 300, 300);
    require(
        delayedStateAtTap == GestureState::Failed && delayed->resets == 1,
        "Scope 5: a recognizer whose touch ended was not excluded"
    );
    require(
        delayed->node()->trackedEvents().empty() && tap->node()->trackedEvents().empty(),
        "Scope 6: the reset did not clear the tracked sets"
    );
    s.touch(3, PointerPhase::Began, 150, 150);
    const auto &tracked = delayed->node()->trackedEvents();
    require(
        tracked.size() == 2 && tracked.contains(uiui::detail::GestureEventIdentifier::touch(3)),
        "Scope 6: the next touch did not track only the event and that touch"
    );
    s.touch(3, PointerPhase::Ended, 150, 150);
}

// Exclusion scope 7: recognizers of different events do not exclude each other (inferred).
void differentEventsDoNotIntersect() {
    Scene s;
    const auto view = s.add(s.root, {0, 0, 400, 400});
    const auto hover = s.attach<uiui::HoverGestureRecognizer>(view);
    std::vector<GestureState> hoverStates;
    const auto hoverTarget =
        uiui::testing::addAction(hover, [&](auto recognizer) { hoverStates.push_back(recognizer->state()); });
    const auto touch = s.attach(view);
    s.dispatcher->dispatchHover({{100, 100}, false});
    require(recognizing(hover->state()), "Scope 7: the hover did not begin");
    s.touch(1, PointerPhase::Began, 100, 100);
    s.touch(1, PointerPhase::Moved, 110, 100);
    s.touch(1, PointerPhase::Moved, 120, 100);
    require(
        touch->moved == 2 && touch->resets == 0,
        "Scope 7: an active hover excluded a possible touch recognizer"
    );
    touch->script = beginOnFirstMove;
    s.touch(1, PointerPhase::Moved, 130, 100);
    require(recognizing(touch->state()), "Scope 7: the touch recognizer did not begin");
    s.dispatcher->dispatchHover({{130, 100}, false});
    require(
        hoverStates.back() == GestureState::Changed && recognizing(touch->state()),
        "Scope 7: the active recognizers excluded each other"
    );
    s.touch(1, PointerPhase::Ended, 130, 100);
}

// Exclusion scope 8: a touch whose identifier equals an event's identifier does not intersect it.
void eventAndTouchKeysAreSeparate() {
    Scene s;
    const auto view = s.add(s.root, {0, 0, 400, 400});
    const auto pinch = s.attach<uiui::PinchGestureRecognizer>(view);
    // The pinch receives touches as well as transform events; it takes only pencil touches here, so the
    // probe's touch meets only the probe.
    pinch->setAllowedPointerKinds({uiui::PointerKind::Pen});
    s.dispatcher->dispatchTransform(
        uiui::testing::pinchTransform({100, 100}, 0.2, s.time += .01, uiui::InputPhase::Began)
    );
    s.dispatcher->dispatchTransform(
        uiui::testing::pinchTransform({100, 100}, 0.1, s.time += .01, uiui::InputPhase::Changed)
    );
    require(recognizing(pinch->state()), "Scope 8: the pinch did not begin");
    const auto &tracked = pinch->node()->trackedEvents();
    require(tracked.size() == 1, "Scope 8: the pinch did not track one event");
    const auto event = tracked.begin()->value;
    const auto probe = s.attach(view);
    s.touch(event, PointerPhase::Began, 100, 100);
    s.touch(event, PointerPhase::Moved, 110, 100);
    require(probe->moved == 1 && probe->resets == 0, "Scope 8: a touch key collided with an event key");
    s.touch(event, PointerPhase::Ended, 110, 100);
}

// Changes outside an event (here disabling a requirement and removing a requirement) leave work for the
// coordinator; the environment requests the host's next display update through the root layer, and that
// update processes it (UiUi's counterpart of the run-loop processing).
void updatesOutsideAnEvent() {
    for (const bool disable : {true, false}) {
        Scene s;
        const auto view = s.add(s.root, {0, 0, 400, 400});
        const auto a = s.attach(view);
        const auto c = s.attach(view);
        a->requireFailureOf(c);
        a->script = beginOnFirstMove;
        s.touch(1, PointerPhase::Began, 100, 100);
        s.touch(1, PointerPhase::Moved, 110, 100);
        require(
            a->actions.empty() && a->hasUnmetFailureRequirements(), "Outside an event: A was not blocked"
        );
        const auto revision = s.root->layer()->localRevision();
        if (disable) {
            c->setEnabled(false);
        } else {
            a->removeFailureRequirement(c);
        }
        require(a->actions.empty(), "Outside an event: the change was processed synchronously");
        require(
            s.root->layer()->localRevision() > revision, "Outside an event: no display update was requested"
        );
        s.update();
        require(
            a->actions == std::vector{GestureState::Began},
            "Outside an event: the next update did not process it"
        );
        s.touch(1, PointerPhase::Ended, 110, 100);
    }
}

// A node that joins another coordinator in a phase other than idle fails with coordinatorChanged, a
// terminated reason: its touches are cancelled, a Cancelled action follows its earlier action, and it
// resets. A coordinator that goes away leaves its nodes' phases, so a node left active fails the same way
// when it next joins.
void coordinatorChanged() {
    for (const bool teardown : {false, true}) {
        auto firstRoot = std::make_shared<uiui::View>();
        auto secondRoot = std::make_shared<uiui::View>();
        firstRoot->setFrame({0, 0, 400, 400});
        secondRoot->setFrame({0, 0, 400, 400});
        auto first = uiui::EventDispatcher::create(firstRoot);
        const auto second = uiui::EventDispatcher::create(secondRoot);
        const auto view = std::make_shared<uiui::View>();
        view->setFrame({0, 0, 400, 400});
        firstRoot->addSubview(view);
        const auto r = std::make_shared<Probe>();
        r->script = beginOnFirstMove;
        view->addGestureRecognizer(r);
        double time = 1;
        uiui::testing::sendTouch(
            first, {1, PointerPhase::Began, {100, 100}, time += .01, uiui::PointerKind::Touch}
        );
        uiui::testing::sendTouch(
            first, {1, PointerPhase::Moved, {110, 100}, time += .01, uiui::PointerKind::Touch}
        );
        require(
            r->actions == std::vector{GestureState::Began}, "coordinatorChanged: the recognizer did not begin"
        );
        if (teardown) {
            first.reset();
            require(r->state() == GestureState::Began, "coordinatorChanged: the teardown changed the phase");
        }
        secondRoot->addSubview(view);
        uiui::testing::sendTouch(
            second, {2, PointerPhase::Began, {100, 100}, time += .01, uiui::PointerKind::Touch}
        );
        require(
            r->actions == std::vector{GestureState::Began, GestureState::Cancelled},
            "coordinatorChanged: the moved recognizer did not send one Cancelled action"
        );
        require(
            r->cancelled == (teardown ? 0 : 1), "coordinatorChanged: the previous touch was not cancelled"
        );
        require(
            r->resets == 1 && r->began == 1 && r->state() == GestureState::Possible,
            "coordinatorChanged: the failed recognizer received the new touch or did not reset"
        );
        uiui::testing::sendTouch(
            second, {2, PointerPhase::Ended, {100, 100}, time += .01, uiui::PointerKind::Touch}
        );
    }
}

// Removing a recognizer from its view, or destroying the view, fails its node at once with
// removedFromContainer, a terminated reason: its touches are cancelled.
void removalFromContainer() {
    {
        Scene s;
        const auto view = s.add(s.root, {0, 0, 400, 400});
        const auto r = s.attach(view);
        r->script = beginOnFirstMove;
        s.touch(1, PointerPhase::Began, 100, 100);
        s.touch(1, PointerPhase::Moved, 110, 100);
        view->removeGestureRecognizer(r);
        require(
            r->cancelled == 1 && r->state() == GestureState::Cancelled &&
                r->actions == std::vector{GestureState::Began, GestureState::Cancelled},
            "Removal: the removed recognizer's touches were not cancelled at once"
        );
        s.touch(1, PointerPhase::Ended, 110, 100);
        require(r->resets == 1, "Removal: the removed recognizer did not reset");
    }
    {
        Scene s;
        auto view = s.add(s.root, {0, 0, 400, 400});
        const auto r = s.attach(view);
        r->script = beginOnFirstMove;
        s.touch(1, PointerPhase::Began, 100, 100);
        s.touch(1, PointerPhase::Moved, 110, 100);
        view->removeFromSuperview();
        view.reset();
        require(
            r->view() == nullptr && r->cancelled == 1 &&
                r->actions == std::vector{GestureState::Began, GestureState::Cancelled},
            "Removal: destroying the view did not cancel its recognizer's touches"
        );
        s.touch(1, PointerPhase::Ended, 110, 100);
    }
}

// A requirement removed from its view and destroyed in another recognizer's action, while a dependent is
// blocked on it, unblocks the dependent in that update.
void requirementDestroyedWhileBlocking() {
    Scene s;
    const auto view = s.add(s.root, {0, 0, 400, 400});
    const auto delegate = std::make_shared<Simultaneous>();
    const auto a = s.attach(view);
    auto c = s.attach(view);
    const auto w = s.attach(view);
    a->setDelegate(delegate);
    c->setDelegate(delegate);
    w->setDelegate(delegate);
    a->requireFailureOf(c);
    a->script = beginOnFirstMove;
    w->script = [](Probe &probe, PointerPhase phase) {
        if (phase == PointerPhase::Moved && probe.moved == 2) {
            probe.request(GestureState::Began);
        }
    };
    std::weak_ptr<Probe> weakC = c;
    std::weak_ptr<uiui::View> weakView = view;
    const auto wTarget = uiui::testing::addAction(w, [&](auto) {
        if (const auto requirement = weakC.lock()) {
            weakView.lock()->removeGestureRecognizer(requirement);
        }
    });
    s.touch(1, PointerPhase::Began, 100, 100);
    s.touch(1, PointerPhase::Moved, 110, 100);
    require(
        a->actions.empty() && a->hasUnmetFailureRequirements(), "Destroyed requirement: A was not blocked"
    );
    c.reset();
    s.touch(1, PointerPhase::Moved, 120, 100);
    require(weakC.expired(), "Destroyed requirement: the requirement outlived its removal");
    require(
        a->unblocks == 1 && !a->actions.empty() && a->actions.front() == GestureState::Began,
        "Destroyed requirement: the dependent did not unblock in the same update"
    );
    s.touch(1, PointerPhase::Ended, 120, 100);
}

// Processing order: nodes whose latest phases are active, ended or failed are processed in container
// order, the shallower container first, whatever order they enqueued in.
void processingOrder() {
    Scene s;
    const auto parent = s.add(s.root, {0, 0, 400, 400});
    const auto child = s.add(parent, {100, 100, 100, 100});
    const auto delegate = std::make_shared<Simultaneous>();
    const auto outer = s.attach(parent);
    const auto inner = s.attach(child);
    outer->setDelegate(delegate);
    inner->setDelegate(delegate);
    outer->script = beginOnFirstMove;
    inner->script = beginOnFirstMove;
    std::vector<const Probe *> order;
    const auto outerTarget = uiui::testing::addAction(outer, [&](auto) { order.push_back(outer.get()); });
    const auto innerTarget = uiui::testing::addAction(inner, [&](auto) { order.push_back(inner.get()); });
    s.touch(1, PointerPhase::Began, 150, 150);
    s.touch(1, PointerPhase::Moved, 160, 150);
    require(inner->moved == 1 && outer->moved == 1, "Processing order: a recognizer missed the movement");
    require(
        order == std::vector<const Probe *>{outer.get(), inner.get()},
        "Processing order: the deeper recognizer, delivered first, was processed first"
    );
    s.touch(1, PointerPhase::Ended, 160, 150);
}
} // namespace

int main() {
    try {
        exclusionWithoutSetState();
        failedRecognizerIsOfferedTheNextTouch();
        activeRecognizersAreNotCancelledByDefault();
        simultaneousDelegate();
        blockedRecognizerExcludes();
        failurePropagation();
        idleRequirementDoesNotBlock();
        shouldBeginTiming();
        removeFailureRequirement();
        resetWaitsForTheSubgraph();
        dynamicRequirementsAskedOncePerAttachment();
        cycleTieBreak();
        sameBranch();
        disableWhileTracking();
        changedWithoutSetState();
        containerOrder();
        disjointAncestorExclusion();
        disjointAncestorPans();
        endedTouchStaysTracked();
        differentEventsDoNotIntersect();
        eventAndTouchKeysAreSeparate();
        updatesOutsideAnEvent();
        coordinatorChanged();
        removalFromContainer();
        requirementDestroyedWhileBlocking();
        processingOrder();
        std::cout << "Gesture arbitration tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
