//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// Delayed touches, view cancellation and ignoreTouch, the attachment of a reset recognizer that changes
// state without a touch, and what happens to touches and recognizers when their view is hidden, disabled,
// made transparent, moved or removed from its window.

#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Gestures/HoverGestureRecognizer/HoverGestureRecognizer.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Gestures/PinchGestureRecognizer/PinchGestureRecognizer.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "UiUi/Views/Control/Control.h"
#include <functional>
#include <iostream>
#include <stdexcept>
#include "Tests/Support/GestureActions.h"
#include "Tests/Support/ScrollInput.h"

namespace {

using uiui::GestureState;
using uiui::PointerPhase;
using uiui::TouchPhase;

void require(bool value, const char *message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

struct Call {
    TouchPhase phase;
    std::vector<uint64_t> identifiers;
    std::vector<ipr::Point> locations;
};

Call call(TouchPhase phase, const uiui::Touches &touches) {
    Call result{phase, {}, {}};
    for (const auto &touch : touches) {
        result.identifiers.push_back(touch->identifier());
        result.locations.push_back(touch->locationInView(nullptr).value_or(ipr::Point{-1, -1}));
    }
    return result;
}

bool same(const Call &value, TouchPhase phase, const std::vector<uint64_t> &identifiers) {
    return value.phase == phase && value.identifiers == identifiers;
}

class RecordingView : public uiui::View {
    public:
    std::vector<Call> calls_;
    std::function<void(TouchPhase, const uiui::Touches &, const uiui::Event &)> observer_;

    void touchesBegan(const uiui::Touches &touches, const uiui::Event &event) override {
        record(TouchPhase::Began, touches, event);
    }

    void touchesMoved(const uiui::Touches &touches, const uiui::Event &event) override {
        record(TouchPhase::Moved, touches, event);
    }

    void touchesEnded(const uiui::Touches &touches, const uiui::Event &event) override {
        record(TouchPhase::Ended, touches, event);
    }

    void touchesCancelled(const uiui::Touches &touches, const uiui::Event &event) override {
        record(TouchPhase::Cancelled, touches, event);
    }

    private:
    void record(TouchPhase phase, const uiui::Touches &touches, const uiui::Event &event) {
        calls_.push_back(call(phase, touches));
        if (const auto observer = observer_) {
            observer(phase, touches, event);
        }
    }
};

// A recognizer that records its touches and changes state only when told to, or when its deadline
// passes.
class ScriptedGestureRecognizer : public uiui::GestureRecognizer {
    public:
    ScriptedGestureRecognizer(bool delaysBegan, bool delaysEnded, bool cancels) {
        setDelaysTouchesBegan(delaysBegan);
        setDelaysTouchesEnded(delaysEnded);
        setCancelsTouchesInView(cancels);
    }

    void change(GestureState state) {
        setState(state);
    }

    std::vector<Call> calls_;
    std::function<void(TouchPhase, const uiui::Touches &, const uiui::Event &)> observer_;
    // The time at which advanceTime moves the recognizer to `timedState_`.
    double deadline_ = 0;
    GestureState timedState_ = GestureState::Failed;
    int resets_ = 0;

    protected:
    void touchesBegan(const uiui::Touches &touches, const uiui::Event &event) override {
        record(TouchPhase::Began, touches, event);
    }

    void touchesMoved(const uiui::Touches &touches, const uiui::Event &event) override {
        record(TouchPhase::Moved, touches, event);
    }

    void touchesEnded(const uiui::Touches &touches, const uiui::Event &event) override {
        record(TouchPhase::Ended, touches, event);
    }

    void touchesCancelled(const uiui::Touches &touches, const uiui::Event &event) override {
        record(TouchPhase::Cancelled, touches, event);
    }

    void advanceTime(double timestamp) override {
        if (deadline_ > 0 && timestamp >= deadline_) {
            deadline_ = 0;
            setState(timedState_);
        }
    }

    void reset() override {
        ++resets_;
    }

    private:
    void record(TouchPhase phase, const uiui::Touches &touches, const uiui::Event &event) {
        calls_.push_back(call(phase, touches));
        if (const auto observer = observer_) {
            observer(phase, touches, event);
        }
    }
};

uiui::TouchContact contact(uint64_t identifier, PointerPhase phase, ipr::Point location) {
    uiui::TouchContact value;
    value.identifier = identifier;
    value.phase = phase;
    value.location = location;
    return value;
}

struct Fixture {
    std::shared_ptr<uiui::View> root = std::make_shared<uiui::View>();
    std::shared_ptr<RecordingView> view = std::make_shared<RecordingView>();
    std::shared_ptr<uiui::EventDispatcher> dispatcher;

    Fixture() {
        root->setFrame({0, 0, 400, 400});
        view->setFrame({0, 0, 400, 400});
        view->setMultipleTouchEnabled(true);
        root->addSubview(view);
        dispatcher = uiui::EventDispatcher::create(root);
    }

    void send(double timestamp, std::vector<uiui::TouchContact> contacts) {
        dispatcher->dispatchTouches({timestamp, std::move(contacts)});
    }
};

// Timer case: a delaysTouchesBegan recognizer that fails from a timer after two moves releases
// the touch: the view receives touchesBegan with the saved location and then one touchesMoved with the
// current location, in the update that processes the failure.
void timerFailureDeliversSavedThenCurrentState() {
    Fixture f;
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    f.view->addGestureRecognizer(recognizer);
    f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
    f.send(1.1, {contact(1, PointerPhase::Moved, {14, 10})});
    f.send(1.2, {contact(1, PointerPhase::Moved, {18, 10})});
    require(f.view->calls_.empty(), "The delayed touch reached its view");
    recognizer->deadline_ = 1.3;
    f.dispatcher->update(1.3);
    require(
        f.view->calls_.size() == 2 && same(f.view->calls_[0], TouchPhase::Began, {1}) &&
            same(f.view->calls_[1], TouchPhase::Moved, {1}),
        "The released touch did not arrive as its saved began and its current move"
    );
    require(
        f.view->calls_[0].locations[0] == ipr::Point{10, 10} &&
            f.view->calls_[1].locations[0] == ipr::Point{18, 10},
        "The released touch did not carry its saved and then its current location"
    );
    f.send(1.4, {contact(1, PointerPhase::Moved, {22, 10})});
    f.send(1.5, {});
    require(
        f.view->calls_.size() == 4 && same(f.view->calls_[2], TouchPhase::Moved, {1}) &&
            same(f.view->calls_[3], TouchPhase::Ended, {1}),
        "The released touch's later phases did not reach the view"
    );
}

// Failing during touchesMoved releases the touch inside the frame's coordinator update (the didUpdate
// handler); the window then sends the frame's touchesMoved as well, because only a sent end is marked,
// producing three callbacks in total.
void moveFailureDeliversTheMoveTwice() {
    Fixture g;
    auto failing = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    g.view->addGestureRecognizer(failing);
    int moves = 0;
    failing->observer_ = [&](TouchPhase phase, const uiui::Touches &, const uiui::Event &) {
        if (phase == TouchPhase::Moved && ++moves == 2) {
            failing->change(GestureState::Failed);
        }
    };
    g.send(1, {contact(2, PointerPhase::Began, {10, 10})});
    g.send(1.1, {contact(2, PointerPhase::Moved, {14, 10})});
    g.send(1.2, {contact(2, PointerPhase::Moved, {18, 10})});
    require(
        g.view->calls_.size() == 3 && same(g.view->calls_[0], TouchPhase::Began, {2}) &&
            same(g.view->calls_[1], TouchPhase::Moved, {2}) &&
            same(g.view->calls_[2], TouchPhase::Moved, {2}),
        "A failure inside the frame did not release the touch before the window's delivery"
    );
    require(
        g.view->calls_[0].locations[0] == ipr::Point{10, 10} &&
            g.view->calls_[1].locations[0] == ipr::Point{18, 10} &&
            g.view->calls_[2].locations[0] == ipr::Point{18, 10},
        "The touch released inside the frame did not carry its saved and current locations"
    );

    // A delaying recognizer that fails on touch end delivers the held began and the end in the same
    // update without re-sending the end.
    Fixture h;
    auto ending = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    h.view->addGestureRecognizer(ending);
    ending->observer_ = [&](TouchPhase phase, const uiui::Touches &, const uiui::Event &) {
        if (phase == TouchPhase::Ended) {
            ending->change(GestureState::Failed);
        }
    };
    h.send(1, {contact(3, PointerPhase::Began, {10, 10})});
    h.send(1.1, {});
    require(
        h.view->calls_.size() == 2 && same(h.view->calls_[0], TouchPhase::Began, {3}) &&
            same(h.view->calls_[1], TouchPhase::Ended, {3}),
        "A failure on the end did not deliver the held began and the end once each"
    );
}

// Several held touches released together reach their view in one call per run of one phase: one
// touchesBegan with every saved state, then one touchesMoved with every current state, and the touches
// show their current state afterwards. Released inside a frame, the window's own touchesMoved follows.
void releasedTouchesArriveInRuns() {
    for (const bool insideFrame : {false, true}) {
        Fixture f;
        auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
        f.view->addGestureRecognizer(recognizer);
        uiui::Touches touches;
        recognizer->observer_ = [&](TouchPhase phase, const uiui::Touches &received, const uiui::Event &) {
            if (phase == TouchPhase::Began) {
                touches = received;
            }
            if (phase == TouchPhase::Moved && insideFrame &&
                received.front()->locationInView(nullptr)->x == 14) {
                recognizer->change(GestureState::Failed);
            }
        };
        f.send(1, {contact(1, PointerPhase::Began, {10, 10}), contact(2, PointerPhase::Began, {20, 10})});
        f.send(2, {contact(1, PointerPhase::Moved, {12, 10}), contact(2, PointerPhase::Moved, {22, 10})});
        require(f.view->calls_.empty(), "The held touches reached the view");
        if (insideFrame) {
            f.send(3, {contact(1, PointerPhase::Moved, {14, 10}), contact(2, PointerPhase::Moved, {24, 10})});
        } else {
            recognizer->deadline_ = 2.5;
            f.dispatcher->update(2.5);
        }
        const size_t expected = insideFrame ? 3 : 2;
        require(
            f.view->calls_.size() == expected && same(f.view->calls_[0], TouchPhase::Began, {1, 2}) &&
                same(f.view->calls_[1], TouchPhase::Moved, {1, 2}),
            "The released touches did not arrive in one call per run"
        );
        const double x = insideFrame ? 14 : 12;
        require(
            f.view->calls_[0].locations == std::vector<ipr::Point>{{10, 10}, {20, 10}} &&
                f.view->calls_[1].locations == std::vector<ipr::Point>{{x, 10}, {x + 10, 10}},
            "The runs did not carry the saved and then the current locations"
        );
        require(
            touches.size() == 2 && touches[0]->phase() == TouchPhase::Stationary &&
                !touches[0]->isDelayed() && touches[0]->locationInView(nullptr) == ipr::Point{x, 10},
            "A released touch did not return to its current state"
        );
    }
}

// A touch delayed by two recognizers is released only when both let go.
void touchReleasedWhenEveryDelayerFails() {
    Fixture f;
    auto first = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    auto second = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    f.view->addGestureRecognizer(first);
    f.root->addGestureRecognizer(second);
    f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
    first->deadline_ = 1.1;
    f.dispatcher->update(1.1);
    require(f.view->calls_.empty(), "The touch was released while a recognizer still delayed it");
    second->deadline_ = 1.2;
    f.dispatcher->update(1.2);
    require(
        f.view->calls_.size() == 1 && same(f.view->calls_[0], TouchPhase::Began, {1}),
        "The touch was not released once every recognizer let go"
    );
}

// A recognizer that delays a touch also delays a touch that begins later, though it does not
// delay touches began.
void delayingRecognizerDelaysLaterBegan() {
    Fixture f;
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(false, true, false);
    f.view->addGestureRecognizer(recognizer);
    f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
    f.send(1.1, {});
    require(
        f.view->calls_.size() == 1 && same(f.view->calls_[0], TouchPhase::Began, {1}),
        "The first touch's began was delayed or its end was not"
    );
    f.send(1.2, {contact(2, PointerPhase::Began, {50, 10})});
    require(f.view->calls_.size() == 1, "The later touch's began was not delayed");
    recognizer->deadline_ = 1.3;
    f.dispatcher->update(1.3);
    require(
        f.view->calls_.size() == 3 && same(f.view->calls_[1], TouchPhase::Ended, {1}) &&
            same(f.view->calls_[2], TouchPhase::Began, {2}),
        "The released touches did not arrive in timestamp order"
    );
}

// Recognition with cancelsTouchesInView: a view that never received touchesBegan gets nothing;
// a view that did gets one touchesCancelled with all its affected touches, and the touches stay with their
// recognizers.
void recognitionCancelsViewDelivery() {
    {
        Fixture f;
        auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, true, true);
        f.view->addGestureRecognizer(recognizer);
        f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
        f.send(1.1, {contact(1, PointerPhase::Moved, {20, 10})});
        recognizer->change(GestureState::Began);
        f.dispatcher->update(1.2);
        f.send(1.3, {contact(1, PointerPhase::Moved, {30, 10})});
        f.send(1.4, {});
        require(
            f.view->calls_.empty(), "A view whose began was delayed received a cancellation or later phases"
        );
    }
    {
        Fixture f;
        auto recognizer = std::make_shared<ScriptedGestureRecognizer>(false, false, true);
        f.view->addGestureRecognizer(recognizer);
        f.send(1, {contact(1, PointerPhase::Began, {10, 10}), contact(2, PointerPhase::Began, {50, 10})});
        f.send(1.1, {contact(1, PointerPhase::Moved, {20, 10}), contact(2, PointerPhase::Moved, {60, 10})});
        recognizer->observer_ = [&](TouchPhase phase, const uiui::Touches &, const uiui::Event &) {
            if (phase == TouchPhase::Moved) {
                recognizer->change(GestureState::Began);
            }
        };
        f.send(1.2, {contact(1, PointerPhase::Moved, {30, 10}), contact(2, PointerPhase::Moved, {70, 10})});
        require(
            f.view->calls_.size() == 3 && same(f.view->calls_[2], TouchPhase::Cancelled, {1, 2}),
            "The view did not receive one cancellation with both touches"
        );
        recognizer->observer_ = {};
        const auto received = recognizer->calls_.size();
        f.send(1.3, {contact(1, PointerPhase::Moved, {40, 10}), contact(2, PointerPhase::Moved, {80, 10})});
        f.send(1.4, {});
        require(f.view->calls_.size() == 3, "A cancelled view received later phases");
        require(
            recognizer->calls_.size() == received + 2 &&
                same(recognizer->calls_.back(), TouchPhase::Ended, {1, 2}),
            "The recognizer lost the touches cancelled for its view"
        );
    }
}

// A recognizer that delays touchesBegan and recognizes without cancelsTouchesInView drops the held
// began unsent; with cancelsTouchesInView the view receives nothing.
void recognitionWithoutCancellationDropsTheHeldBegan() {
    for (const bool cancels : {false, true}) {
        Fixture f;
        auto pan = std::make_shared<uiui::PanGestureRecognizer>();
        pan->setDelaysTouchesBegan(true);
        pan->setCancelsTouchesInView(cancels);
        f.view->addGestureRecognizer(pan);
        double x = 100;
        f.send(0, {contact(1, PointerPhase::Began, {x, 200})});
        double time = 0;
        while (pan->state() == GestureState::Possible && x < 200) {
            x += 4;
            time += 1.0 / 60;
            f.send(time, {contact(1, PointerPhase::Moved, {x, 200})});
        }
        require(pan->state() == GestureState::Began, "The pan did not recognize");
        const double recognizedAt = x;
        for (int frame = 0; frame < 5; ++frame) {
            x += 4;
            time += 1.0 / 60;
            f.send(time, {contact(1, PointerPhase::Moved, {x, 200})});
        }
        f.send(time + 1.0 / 60, {});
        if (cancels) {
            require(f.view->calls_.empty(), "A delaying, cancelling pan let the view receive the touch");
            continue;
        }
        require(
            !f.view->calls_.empty() && f.view->calls_.front().phase == TouchPhase::Moved &&
                f.view->calls_.front().locations[0].x == recognizedAt,
            "The view did not start with a move at the recognition location"
        );
        require(
            f.view->calls_.size() == 7, "The view did not receive every move after recognition and the end"
        );
        require(f.view->calls_.back().phase == TouchPhase::Ended, "The view did not receive the end");
        for (const auto &value : f.view->calls_) {
            require(value.phase != TouchPhase::Began, "The held began was delivered");
        }
    }
    // A tap recognizes on the end: the view receives touchesEnded alone.
    Fixture f;
    auto tap = std::make_shared<uiui::TapGestureRecognizer>();
    tap->setDelaysTouchesBegan(true);
    tap->setCancelsTouchesInView(false);
    f.view->addGestureRecognizer(tap);
    f.send(0, {contact(2, PointerPhase::Began, {100, 100})});
    f.send(0.1, {});
    require(
        tap->state() == GestureState::Possible || tap->state() == GestureState::Ended, "Unexpected tap state"
    );
    require(
        f.view->calls_.size() == 1 && same(f.view->calls_[0], TouchPhase::Ended, {2}),
        "The view did not receive the tap's end alone"
    );
}

// delaysTouchesEnded holds the end until the recognizer fails.
void delayedEndWaitsForFailure() {
    Fixture f;
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(false, true, false);
    f.view->addGestureRecognizer(recognizer);
    f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
    f.send(1.1, {});
    require(f.view->calls_.size() == 1, "The end was not delayed");
    recognizer->deadline_ = 1.5;
    f.dispatcher->update(1.2);
    require(f.view->calls_.size() == 1, "The end was released before the recognizer failed");
    f.dispatcher->update(1.5);
    require(
        f.view->calls_.size() == 2 && same(f.view->calls_[1], TouchPhase::Ended, {1}),
        "The end was not delivered when the recognizer failed"
    );
}

// ignoreTouch: the recognizer stops receiving the touch and releases its delay of it when it
// was the only delayer. Called from the recognizer's own callback.
void ignoredTouchIsReleased() {
    Fixture f;
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    // A recognizer that recognizes alongside it, to give the coordinator work.
    auto trigger = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
    recognizer->setSimultaneousRecognition([](auto) { return true; });
    trigger->setSimultaneousRecognition([](auto) { return true; });
    f.view->addGestureRecognizer(recognizer);
    f.root->addGestureRecognizer(trigger);
    recognizer->observer_ = [&](TouchPhase phase, const uiui::Touches &touches, const uiui::Event &event) {
        if (phase == TouchPhase::Moved) {
            for (const auto &touch : touches) {
                if (touch->identifier() == 1) {
                    recognizer->ignoreTouch(touch, event);
                }
            }
        }
    };
    f.send(1, {contact(1, PointerPhase::Began, {10, 10}), contact(2, PointerPhase::Began, {50, 10})});
    f.send(1.1, {contact(1, PointerPhase::Moved, {20, 10}), contact(2, PointerPhase::Moved, {60, 10})});
    require(
        recognizer->calls_.size() == 2 && same(recognizer->calls_[1], TouchPhase::Moved, {1, 2}),
        "The recognizer did not receive both moves"
    );
    // The released touch is queued and stays delayed until the coordinator next processes an update: the
    // coordinator calls its didUpdate handler, which sends delayed touches, only when it has work, and a
    // Possible recognizer that receives a move enqueues nothing.
    require(f.view->calls_.empty(), "The ignored touch was sent without a coordinator update");
    trigger->change(GestureState::Began);
    f.dispatcher->update(1.15);
    require(
        f.view->calls_.size() == 2 && same(f.view->calls_[0], TouchPhase::Began, {1}) &&
            same(f.view->calls_[1], TouchPhase::Moved, {1}),
        "The ignored touch's delay was not released"
    );
    f.send(1.2, {contact(1, PointerPhase::Moved, {30, 10}), contact(2, PointerPhase::Moved, {70, 10})});
    require(
        same(recognizer->calls_.back(), TouchPhase::Moved, {2}),
        "The recognizer still received the ignored touch"
    );
    require(same(f.view->calls_.back(), TouchPhase::Moved, {1}), "The ignored touch did not reach its view");

    // A second delayer keeps the touch delayed after the first ignores it.
    Fixture g;
    auto ignoring = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    auto holding = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    g.view->addGestureRecognizer(ignoring);
    g.root->addGestureRecognizer(holding);
    g.send(1, {contact(3, PointerPhase::Began, {10, 10})});
    ignoring->observer_ = [&](TouchPhase phase, const uiui::Touches &touches, const uiui::Event &event) {
        if (phase == TouchPhase::Moved) {
            ignoring->ignoreTouch(touches.front(), event);
        }
    };
    g.send(1.1, {contact(3, PointerPhase::Moved, {20, 10})});
    g.dispatcher->update(1.2);
    require(g.view->calls_.empty(), "A touch another recognizer delays was released");
}

// Ownership: a delaying recognizer destroyed while it holds a touch releases it; one removed from its view
// fails with removedFromContainer and releases it; a view destroyed while its touch is delayed receives
// nothing and nothing crashes.
void ownershipWhileDelayed() {
    {
        Fixture f;
        auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
        f.view->addGestureRecognizer(recognizer);
        f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
        std::weak_ptr<ScriptedGestureRecognizer> weak = recognizer;
        f.view->removeGestureRecognizer(recognizer);
        recognizer.reset();
        require(weak.expired(), "The removed recognizer outlived its owners");
        f.dispatcher->update(1.1);
        f.send(1.2, {contact(1, PointerPhase::Moved, {12, 10})});
        require(
            !f.view->calls_.empty() && same(f.view->calls_[0], TouchPhase::Began, {1}),
            "A touch held by a removed recognizer never reached its view"
        );
    }
    {
        Fixture f;
        auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
        f.root->addGestureRecognizer(recognizer);
        f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
        std::weak_ptr<RecordingView> weakView = f.view;
        f.view->removeFromSuperview();
        f.view.reset();
        require(weakView.expired(), "A delayed touch retained its view");
        recognizer->deadline_ = 1.1;
        f.dispatcher->update(1.1);
        f.send(1.2, {});
        require(
            f.dispatcher->activePointerCount() == 0, "The touch of a destroyed view outlived its contact"
        );
    }
    {
        // The destructor of a recognizer that still delays a touch releases it.
        Fixture f;
        {
            auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
            f.root->addGestureRecognizer(recognizer);
            f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
            require(f.view->calls_.empty(), "The touch was not delayed");
            f.root->removeGestureRecognizer(recognizer);
        }
        f.dispatcher->update(1.1);
        require(
            f.view->calls_.size() == 1 && same(f.view->calls_[0], TouchPhase::Began, {1}),
            "A destroyed recognizer's delayed touch was not released"
        );
    }
}

// Cancelling every touch drops a delayed touch's held began: the recognizer fails on the cancellation and
// its release reaches sendDelayedTouches, which drops a touch cancelled before its saved began was sent
// and clears its delay; the held began never reaches the view.
void cancellationDropsDelayedTouches() {
    Fixture f;
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    f.view->addGestureRecognizer(recognizer);
    std::shared_ptr<uiui::Touch> touch;
    recognizer->observer_ = [&](TouchPhase phase, const uiui::Touches &touches, const uiui::Event &) {
        if (phase == TouchPhase::Began) {
            touch = touches.front();
        }
        if (phase == TouchPhase::Cancelled) {
            recognizer->change(GestureState::Failed);
        }
    };
    f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
    require(touch && touch->isDelayed(), "The touch was not delayed");
    f.dispatcher->cancelAllPointers();
    f.dispatcher->update(1.1);
    // The drop clears the touch's delay inside the cancellation's sendEvent:, before the window delivers
    // the event, so the view receives touchesCancelled for a touch whose began it never received:
    // _touchesForResponder:withPhase: skips a Cancelled touch only while it is delayed or after its
    // touchesEnded was sent.
    require(
        f.view->calls_.size() == 1 && same(f.view->calls_[0], TouchPhase::Cancelled, {1}),
        "The view did not receive the cancellation alone"
    );
    require(
        !recognizer->calls_.empty() && same(recognizer->calls_.back(), TouchPhase::Cancelled, {1}),
        "The recognizer did not receive the cancellation"
    );
    require(!touch->isDelayed(), "The dropped touch stayed delayed");
    require(f.dispatcher->activePointerCount() == 0, "The cancelled touch stayed in the touch map");
}

// When a tap recognizer cancels touches in view, delaying touchesBegan sends nothing to the view,
// whereas not delaying sends touchesBegan followed by touchesCancelled upon recognition.
void tapRecognitionCancelsViewDelivery() {
    for (const bool delays : {true, false}) {
        Fixture f;
        auto tap = std::make_shared<uiui::TapGestureRecognizer>();
        tap->setDelaysTouchesBegan(delays);
        tap->setCancelsTouchesInView(true);
        f.view->addGestureRecognizer(tap);
        int actions = 0;
        const auto tapTarget = uiui::testing::addAction(tap, [&](auto) { ++actions; });
        f.send(0, {contact(1, PointerPhase::Began, {100, 100})});
        f.send(0.1, {});
        f.dispatcher->update(0.2);
        require(actions == 1, "The tap did not recognize");
        if (delays) {
            require(f.view->calls_.empty(), "A delaying, cancelling tap let the view receive the touch");
        } else {
            require(
                f.view->calls_.size() == 2 && same(f.view->calls_[0], TouchPhase::Began, {1}) &&
                    same(f.view->calls_[1], TouchPhase::Cancelled, {1}),
                "A cancelling tap did not cancel the view's began touch"
            );
        }
    }
}

// F2: host cancellation cancels the touches still in the event. A touch that ended in the previous frame
// left the event at the end of that frame, so it is not delivered again.
void hostCancellationSendsOnlyLiveTouches() {
    Fixture f;
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
    f.view->addGestureRecognizer(recognizer);
    f.send(1, {contact(1, PointerPhase::Began, {10, 10}), contact(2, PointerPhase::Began, {50, 10})});
    f.send(1.1, {contact(2, PointerPhase::Moved, {60, 10})});
    f.dispatcher->cancelAllPointers();
    require(
        recognizer->calls_.size() == 4 && same(recognizer->calls_[0], TouchPhase::Began, {1, 2}) &&
            same(recognizer->calls_[1], TouchPhase::Moved, {2}) &&
            same(recognizer->calls_[2], TouchPhase::Ended, {1}) &&
            same(recognizer->calls_[3], TouchPhase::Cancelled, {2}),
        "Host cancellation delivered an ended touch again"
    );
    require(
        same(f.view->calls_.back(), TouchPhase::Cancelled, {2}), "The view did not receive the cancellation"
    );

    // cancelPointer for two touches in turn, and a contact that begins under an identifier in use.
    Fixture g;
    auto other = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
    g.view->addGestureRecognizer(other);
    g.send(1, {contact(3, PointerPhase::Began, {10, 10}), contact(4, PointerPhase::Began, {50, 10})});
    g.dispatcher->cancelPointer(3);
    g.dispatcher->cancelPointer(4);
    require(
        other->calls_.size() == 3 && same(other->calls_[1], TouchPhase::Cancelled, {3}) &&
            same(other->calls_[2], TouchPhase::Cancelled, {4}),
        "cancelPointer delivered a touch more than once"
    );
    g.send(2, {contact(5, PointerPhase::Began, {10, 10})});
    g.send(3, {contact(5, PointerPhase::Began, {20, 10})});
    require(
        same(g.view->calls_.back(), TouchPhase::Began, {5}), "The reused identifier did not begin a touch"
    );
    require(
        same(g.view->calls_[g.view->calls_.size() - 2], TouchPhase::Cancelled, {5}),
        "The previous touch of a reused identifier was not cancelled once"
    );
}

// F3: ignoreTouch on a lone possible recognizer's only delayed touch queues the touch, but the coordinator
// has no work, so its didUpdate handler does not run and the touch stays delayed: setTracking on the node
// only edits its tracked set.
void loneIgnoredTouchStaysQueued() {
    Fixture f;
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    f.view->addGestureRecognizer(recognizer);
    std::shared_ptr<uiui::Touch> touch;
    recognizer->observer_ = [&](TouchPhase phase, const uiui::Touches &touches, const uiui::Event &event) {
        if (phase == TouchPhase::Began) {
            touch = touches.front();
        }
        if (phase == TouchPhase::Moved) {
            recognizer->ignoreTouch(touches.front(), event);
        }
    };
    f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
    f.send(1.1, {contact(1, PointerPhase::Moved, {20, 10})});
    f.send(1.2, {contact(1, PointerPhase::Moved, {30, 10})});
    f.send(1.3, {});
    for (double time = 1.4; time < 2; time += 0.1) {
        f.dispatcher->update(time);
    }
    require(f.view->calls_.empty(), "A touch queued without coordinator work reached its view");
    require(touch->isDelayed(), "The queued touch was no longer delayed");
    require(recognizer->calls_.size() == 2, "The recognizer kept receiving the ignored touch");
}

// F1: a view moved by addSubview from its window into a parent outside any window has its recognizers
// cancelled; one moved directly into another window keeps them, since _willMoveToWindow: cancels only when
// the new window is nil, but its touch drops them.
void viewMovedOutOfItsWindow() {
    {
        Fixture f;
        auto recognizer = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
        f.view->addGestureRecognizer(recognizer);
        f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
        recognizer->change(GestureState::Began);
        f.dispatcher->update(1.05);
        auto offscreen = std::make_shared<uiui::View>();
        offscreen->addSubview(f.view);
        require(
            recognizer->state() == GestureState::Cancelled &&
                same(recognizer->calls_.back(), TouchPhase::Cancelled, {1}),
            "A view moved out of its window kept its recognizer"
        );
        f.dispatcher->update(1.1);
        require(!f.dispatcher->hasPendingGestures(), "The cancelled recognizer stayed attached");
    }
    {
        Fixture f;
        auto otherRoot = std::make_shared<uiui::View>();
        otherRoot->setFrame({0, 0, 400, 400});
        const auto otherDispatcher = uiui::EventDispatcher::create(otherRoot);
        auto recognizer = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
        f.view->addGestureRecognizer(recognizer);
        std::shared_ptr<uiui::Touch> touch;
        recognizer->observer_ = [&](TouchPhase phase, const uiui::Touches &touches, const uiui::Event &) {
            if (phase == TouchPhase::Began) {
                touch = touches.front();
            }
        };
        f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
        recognizer->change(GestureState::Began);
        f.dispatcher->update(1.05);
        otherRoot->addSubview(f.view);
        require(
            recognizer->state() == GestureState::Began, "A move into another window cancelled the recognizer"
        );
        require(
            touch->gestureRecognizers().empty() && !touch->view(),
            "The moved view's touch kept its recognizer or view"
        );
    }
}

// F6: cancelling every input cancels the scroll and transform recognizers still receiving their sequence
// and the hover recognizers.
void hostCancellationCancelsOtherInputs() {
    auto root = std::make_shared<uiui::View>();
    root->setFrame({0, 0, 400, 400});
    auto dispatcher = uiui::EventDispatcher::create(root);
    auto pan = std::make_shared<uiui::PanGestureRecognizer>();
    pan->setAllowedScrollTypesMask(uiui::ScrollTypeMask::All);
    auto pinch = std::make_shared<uiui::PinchGestureRecognizer>();
    auto hover = std::make_shared<uiui::HoverGestureRecognizer>();
    pan->setSimultaneousRecognition([](auto) { return true; });
    pinch->setSimultaneousRecognition([](auto) { return true; });
    hover->setSimultaneousRecognition([](auto) { return true; });
    root->addGestureRecognizer(pan);
    root->addGestureRecognizer(pinch);
    root->addGestureRecognizer(hover);
    dispatcher->dispatchScroll(uiui::testing::trackpadScroll({100, 100}, {}, 1, uiui::InputPhase::Began));
    dispatcher->dispatchScroll(
        uiui::testing::trackpadScroll({100, 100}, {0, 15}, 1.05, uiui::InputPhase::Changed)
    );
    dispatcher->dispatchScroll(
        uiui::testing::trackpadScroll({100, 100}, {0, 5}, 1.1, uiui::InputPhase::Changed)
    );
    dispatcher->dispatchTransform(
        uiui::testing::pinchTransform({100, 100}, 0.2, 1.1, uiui::InputPhase::Began)
    );
    dispatcher->dispatchTransform(
        uiui::testing::pinchTransform({100, 100}, 0.1, 1.15, uiui::InputPhase::Changed)
    );
    dispatcher->dispatchTransform(
        uiui::testing::pinchTransform({100, 100}, 0.1, 1.17, uiui::InputPhase::Changed)
    );
    dispatcher->dispatchHover({{100, 100}});
    dispatcher->dispatchHover({{110, 100}});
    require(
        pan->state() == GestureState::Changed && pinch->state() == GestureState::Changed &&
            hover->state() == GestureState::Changed,
        "The recognizers did not recognize their inputs"
    );
    std::vector<GestureState> states(3, GestureState::Possible);
    const auto panTarget = uiui::testing::addAction(pan, [&](auto sender) { states[0] = sender->state(); });
    const auto pinchTarget =
        uiui::testing::addAction(pinch, [&](auto sender) { states[1] = sender->state(); });
    const auto hoverTarget =
        uiui::testing::addAction(hover, [&](auto sender) { states[2] = sender->state(); });
    dispatcher->cancelAllPointers();
    require(states[0] == GestureState::Cancelled, "Host cancellation left the scroll recognizer recognizing");
    require(
        states[1] == GestureState::Cancelled, "Host cancellation left the transform recognizer recognizing"
    );
    require(states[2] == GestureState::Cancelled, "Host cancellation left the hover recognizer recognizing");
    dispatcher->update(1.2);
    require(!dispatcher->hasPendingGestures(), "A cancelled recognizer stayed attached");
}

// F5: a view that leaves its window while its delayed began is delivered loses the catch-up move, which
// sendDelayedTouches sends only to a responder with an event-receiving window, but gets the touch's
// responder back when the touch reloads its delivered state, so it keeps receiving the touch's later
// phases.
void viewRemovedDuringItsDelayedDelivery() {
    Fixture f;
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(true, false, false);
    auto keeper = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
    recognizer->setSimultaneousRecognition([](auto) { return true; });
    keeper->setSimultaneousRecognition([](auto) { return true; });
    f.root->addGestureRecognizer(recognizer);
    f.root->addGestureRecognizer(keeper);
    f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
    f.send(2, {contact(1, PointerPhase::Moved, {12, 10})});
    f.view->observer_ = [&](TouchPhase phase, const uiui::Touches &, const uiui::Event &) {
        if (phase == TouchPhase::Began) {
            f.view->removeFromSuperview();
        }
    };
    recognizer->change(GestureState::Failed);
    f.dispatcher->update(2.5);
    f.send(3, {contact(1, PointerPhase::Moved, {14, 10})});
    f.send(4, {});
    require(
        f.view->calls_.size() == 3 && same(f.view->calls_[0], TouchPhase::Began, {1}) &&
            same(f.view->calls_[1], TouchPhase::Moved, {1}) &&
            same(f.view->calls_[2], TouchPhase::Ended, {1}),
        "A view removed during its delayed delivery did not keep its touch"
    );
    require(
        f.view->calls_[1].locations[0] == ipr::Point{14, 10}, "The removed view received the catch-up move"
    );
}

// Lifetime: a recognizer action that destroys the window's dispatcher while the coordinator processes an
// abort outside any dispatch (the view leaving its window) must not free the coordinator mid-pass.
void dispatcherDestroyedDuringAbort() {
    auto root = std::make_shared<uiui::View>();
    root->setFrame({0, 0, 400, 400});
    auto view = std::make_shared<RecordingView>();
    view->setFrame({0, 0, 400, 400});
    root->addSubview(view);
    auto dispatcher = uiui::EventDispatcher::create(root);
    root.reset();
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
    view->addGestureRecognizer(recognizer);
    dispatcher->dispatchTouches({1, {contact(1, PointerPhase::Began, {10, 10})}});
    recognizer->change(GestureState::Began);
    dispatcher->update(1.05);
    bool cancelled = false;
    const auto recognizerTarget = uiui::testing::addAction(recognizer, [&](auto sender) {
        if (sender->state() == GestureState::Cancelled) {
            cancelled = true;
            dispatcher.reset();
        }
    });
    view->removeFromSuperview();
    require(cancelled && !dispatcher, "The recognizer was not cancelled when its view left the window");
}

void resetRecognizerRejoinsItsCoordinator() {
    Fixture f;
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
    f.view->addGestureRecognizer(recognizer);
    int actions = 0;
    std::vector<GestureState> states;
    const auto recognizerTarget = uiui::testing::addAction(recognizer, [&](auto sender) {
        ++actions;
        states.push_back(sender->state());
    });
    f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
    recognizer->change(GestureState::Failed);
    f.send(1.1, {});
    f.dispatcher->update(1.2);
    require(
        recognizer->resets_ == 1 && recognizer->state() == GestureState::Possible,
        "The recognizer did not reset"
    );
    require(!f.dispatcher->hasPendingGestures(), "The reset recognizer stayed attached");
    recognizer->change(GestureState::Failed);
    require(
        recognizer->state() == GestureState::Possible && !f.dispatcher->hasPendingGestures(),
        "Failing an idle recognizer attached it"
    );
    recognizer->change(GestureState::Began);
    require(f.dispatcher->hasPendingGestures(), "Setting the state of an idle recognizer did not attach it");
    f.dispatcher->update(1.3);
    require(actions == 1 && states.back() == GestureState::Began, "The attached recognizer did not begin");
    recognizer->change(GestureState::Ended);
    f.dispatcher->update(1.4);
    require(actions == 2 && states.back() == GestureState::Ended, "The attached recognizer did not end");
    f.dispatcher->update(1.5);
    require(
        recognizer->resets_ == 2 && !f.dispatcher->hasPendingGestures(), "The recognizer did not reset again"
    );

    // A timer that recognizes after the reset, as a long press or a delayed recognition would.
    recognizer->timedState_ = GestureState::Began;
    recognizer->deadline_ = 2;
    f.send(1.9, {contact(2, PointerPhase::Began, {10, 10})});
    recognizer->change(GestureState::Failed);
    f.send(1.95, {});
    f.dispatcher->update(1.96);
    require(recognizer->resets_ == 3, "The recognizer did not reset after its second touch");
    recognizer->deadline_ = 0;
    recognizer->change(GestureState::Began);
    f.dispatcher->update(2.1);
    require(actions == 3, "The timer's recognition after reset was not delivered");
}

// What UIKit does when a touch's view changes mid-gesture: hiding it, disabling its interaction, making it
// transparent or moving it inside its window changes nothing. Removing it from its window cancels its
// recognizers and clears its touches without a view callback.
void viewChangesMidGesture() {
    Fixture f;
    auto parent = std::make_shared<uiui::View>();
    parent->setFrame({0, 0, 400, 400});
    f.root->insertSubview(parent, 0);
    auto recognizer = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
    auto outer = std::make_shared<ScriptedGestureRecognizer>(false, false, false);
    recognizer->setSimultaneousRecognition([](auto) { return true; });
    outer->setSimultaneousRecognition([](auto) { return true; });
    f.view->addGestureRecognizer(recognizer);
    f.root->addGestureRecognizer(outer);
    f.send(1, {contact(1, PointerPhase::Began, {10, 10})});
    recognizer->change(GestureState::Began);
    f.dispatcher->update(1.05);
    f.view->setHidden(true);
    f.view->setUserInteractionEnabled(false);
    f.view->setAlpha(0);
    parent->addSubview(f.view);
    f.dispatcher->update(1.1);
    f.send(1.2, {contact(1, PointerPhase::Moved, {20, 10})});
    require(
        recognizer->state() == GestureState::Changed,
        "A view change inside the window cancelled the recognizer"
    );
    require(
        same(recognizer->calls_.back(), TouchPhase::Moved, {1}), "The recognizer stopped receiving its touch"
    );
    require(same(f.view->calls_.back(), TouchPhase::Moved, {1}), "The view stopped receiving its touch");

    std::vector<GestureState> states;
    const auto recognizerTarget =
        uiui::testing::addAction(recognizer, [&](auto sender) { states.push_back(sender->state()); });
    const auto viewCalls = f.view->calls_.size();
    f.view->removeFromSuperview();
    require(
        !states.empty() && states.back() == GestureState::Cancelled &&
            same(recognizer->calls_.back(), TouchPhase::Cancelled, {1}),
        "Removing the view from its window did not cancel its recognizer"
    );
    f.send(1.3, {contact(1, PointerPhase::Moved, {30, 10})});
    require(f.view->calls_.size() == viewCalls, "The removed view received a callback");
    require(same(outer->calls_.back(), TouchPhase::Moved, {1}), "An ancestor's recognizer lost the touch");
    f.send(1.4, {});
    require(same(outer->calls_.back(), TouchPhase::Ended, {1}), "An ancestor's recognizer missed the end");
}

} // namespace

void delayedDeliveryKeepsButtonsAndModifiers() {
    struct Probe : uiui::Control {
        std::vector<std::pair<uiui::EventButtonMask, uiui::KeyModifierFlags>> seen;

        void touchesBegan(const uiui::Touches &touches, const uiui::Event &event) override {
            seen.emplace_back(event.buttonMask(), event.modifierFlags());
            Control::touchesBegan(touches, event);
        }
    };

    for (const bool secondary : {true, false}) {
        auto root = std::make_shared<uiui::View>();
        root->setFrame({0, 0, 400, 400});
        auto control = std::make_shared<Probe>();
        control->setFrame({50, 50, 100, 100});
        root->addSubview(control);
        auto tap = std::make_shared<uiui::TapGestureRecognizer>(2);
        tap->setDelaysTouchesBegan(true);
        root->addGestureRecognizer(tap);
        const auto dispatcher = uiui::EventDispatcher::create(root);
        int downs = 0;
        control->addAction([&](auto) { ++downs; }, uiui::ControlEvent::TouchDown);
        const auto buttons = secondary ? uiui::EventButtonMask::Secondary : uiui::EventButtonMask::Primary;
        uiui::TouchContact contact;
        contact.identifier = 3;
        contact.phase = PointerPhase::Began;
        contact.location = {100, 100};
        // A touch whose event holds buttons, as the UIKit host reports a pointer touch (UiUi recognizers
        // refuse a mouse contact without its primary button).
        contact.kind = uiui::PointerKind::Touch;
        dispatcher->dispatchTouches({1, {contact}, buttons, uiui::KeyModifierFlags::Shift});
        contact.phase = PointerPhase::Ended;
        dispatcher->dispatchTouches({1.05, {contact}, buttons, uiui::KeyModifierFlags::Shift});
        require(control->seen.empty(), "The double tap did not delay the touch");
        // The double tap fails once its intertap deadline passes and releases the saved began.
        for (double time = 1.1; time < 2; time += 0.1) {
            dispatcher->update(time);
        }
        require(
            control->seen.size() == 1 && control->seen.front().first == buttons &&
                control->seen.front().second == uiui::KeyModifierFlags::Shift,
            "The delayed touchesBegan lost the event's buttons or modifiers"
        );
        require(downs == (secondary ? 0 : 1), "A delayed secondary click tracked the control");
    }
}

int main() {
    try {
        timerFailureDeliversSavedThenCurrentState();
        moveFailureDeliversTheMoveTwice();
        releasedTouchesArriveInRuns();
        touchReleasedWhenEveryDelayerFails();
        delayingRecognizerDelaysLaterBegan();
        recognitionCancelsViewDelivery();
        recognitionWithoutCancellationDropsTheHeldBegan();
        delayedEndWaitsForFailure();
        ignoredTouchIsReleased();
        ownershipWhileDelayed();
        cancellationDropsDelayedTouches();
        tapRecognitionCancelsViewDelivery();
        hostCancellationSendsOnlyLiveTouches();
        loneIgnoredTouchStaysQueued();
        viewMovedOutOfItsWindow();
        hostCancellationCancelsOtherInputs();
        viewRemovedDuringItsDelayedDelivery();
        dispatcherDestroyedDuringAbort();
        resetRecognizerRejoinsItsCoordinator();
        viewChangesMidGesture();
        delayedDeliveryKeepsButtonsAndModifiers();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "Delayed touch delivery tests passed\n";
    return 0;
}
