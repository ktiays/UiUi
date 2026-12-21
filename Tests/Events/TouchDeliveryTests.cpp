//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// Per-frame touch delivery and the frames hosts and test input build.

#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Gestures/PinchGestureRecognizer/PinchGestureRecognizer.h"
#include "UiUi/Testing/TouchDigitizer.h"
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {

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
};

std::vector<uint64_t> identifiers(const uiui::Touches &touches) {
    std::vector<uint64_t> result;
    for (const auto &touch : touches) {
        result.push_back(touch->identifier());
    }
    return result;
}

// Records every touches call and never changes state, so it stays Possible and receives every frame.
class RecordingGestureRecognizer : public uiui::GestureRecognizer {
    public:
    RecordingGestureRecognizer() {
        setCancelsTouchesInView(false);
        setDelaysTouchesEnded(false);
    }

    void fail() {
        setState(uiui::GestureState::Failed);
    }

    std::vector<Call> calls_;
    std::function<void(TouchPhase, const uiui::Touches &, const uiui::Event &)> observer_;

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

    private:
    void record(TouchPhase phase, const uiui::Touches &touches, const uiui::Event &event) {
        calls_.push_back({phase, identifiers(touches)});
        if (observer_) {
            observer_(phase, touches, event);
        }
    }
};

class RecordingView : public uiui::View {
    public:
    std::vector<Call> calls_;
    // The touches' locations in root coordinates at each call.
    std::vector<std::vector<ipr::Point>> locations_;
    uiui::Touches touches_;
    std::function<void(TouchPhase, const uiui::Touches &)> observer_;

    void touchesBegan(const uiui::Touches &touches, const uiui::Event &) override {
        record(TouchPhase::Began, touches);
    }

    void touchesMoved(const uiui::Touches &touches, const uiui::Event &) override {
        record(TouchPhase::Moved, touches);
    }

    void touchesEnded(const uiui::Touches &touches, const uiui::Event &) override {
        record(TouchPhase::Ended, touches);
    }

    void touchesCancelled(const uiui::Touches &touches, const uiui::Event &) override {
        record(TouchPhase::Cancelled, touches);
    }

    private:
    void record(TouchPhase phase, const uiui::Touches &touches) {
        calls_.push_back({phase, identifiers(touches)});
        std::vector<ipr::Point> locations;
        for (const auto &touch : touches) {
            locations.push_back(touch->locationInView(nullptr).value_or(ipr::Point{-1, -1}));
        }
        locations_.push_back(std::move(locations));
        touches_.insert(touches_.end(), touches.begin(), touches.end());
        if (const auto observer = observer_) {
            observer(phase, touches);
        }
    }
};

uiui::TouchContact contact(
    uint64_t identifier, PointerPhase phase, ipr::Point location, std::optional<uint32_t> pathIndex = {}
) {
    uiui::TouchContact value;
    value.identifier = identifier;
    value.phase = phase;
    value.location = location;
    value.pathIndex = pathIndex;
    return value;
}

bool sameCall(const Call &call, TouchPhase phase, const std::vector<uint64_t> &expected) {
    return call.phase == phase && call.identifiers == expected;
}

struct Fixture {
    std::shared_ptr<uiui::View> root = std::make_shared<uiui::View>();
    std::shared_ptr<RecordingView> left = std::make_shared<RecordingView>();
    std::shared_ptr<RecordingView> right = std::make_shared<RecordingView>();
    std::shared_ptr<RecordingGestureRecognizer> recognizer = std::make_shared<RecordingGestureRecognizer>();
    std::shared_ptr<uiui::EventDispatcher> dispatcher;

    Fixture() {
        root->setFrame({0, 0, 400, 400});
        left->setFrame({0, 0, 200, 400});
        left->setMultipleTouchEnabled(true);
        right->setFrame({200, 0, 200, 400});
        root->addSubview(left);
        root->addSubview(right);
        root->addGestureRecognizer(recognizer);
        dispatcher = uiui::EventDispatcher::create(root);
    }

    void send(double timestamp, std::vector<uiui::TouchContact> contacts) {
        dispatcher->dispatchTouches({timestamp, std::move(contacts)});
    }
};

void framesBatchContactsAndSkipStationaryTouches() {
    Fixture f;
    // Two contacts beginning on one view and a third on another, in one frame.
    f.send(
        1,
        {contact(1, PointerPhase::Began, {50, 50}),
         contact(2, PointerPhase::Began, {60, 60}),
         contact(3, PointerPhase::Began, {300, 50})}
    );
    require(
        f.recognizer->calls_.size() == 1 && sameCall(f.recognizer->calls_[0], TouchPhase::Began, {1, 2, 3}),
        "The recognizer did not receive the frame's began touches in one call"
    );
    require(
        f.left->calls_.size() == 1 && sameCall(f.left->calls_[0], TouchPhase::Began, {1, 2}),
        "A responder did not receive its began touches in one call"
    );
    require(
        f.right->calls_.size() == 1 && sameCall(f.right->calls_[0], TouchPhase::Began, {3}),
        "The second responder did not receive its own touch"
    );
    const auto touches = f.left->touches_;
    require(
        touches[0]->phase() == TouchPhase::Stationary && touches[1]->phase() == TouchPhase::Stationary,
        "Began touches did not become Stationary after the frame"
    );

    // Contact 2 moves while contacts 1 and 3 hold still.
    bool observed = false;
    f.recognizer->observer_ = [&](TouchPhase, const uiui::Touches &, const uiui::Event &event) {
        observed = true;
        require(event.allTouches().size() == 3, "The frame's event did not hold every contact");
        require(touches[0]->phase() == TouchPhase::Stationary, "The held contact was not Stationary");
        require(f.recognizer->numberOfTouches() == 3, "numberOfTouches did not count Stationary touches");
        const auto location = f.recognizer->locationInView(nullptr);
        // Centroid of (50, 50), (70, 60), and (300, 50): (420 / 3, 160 / 3).
        require(
            location && std::abs(location->x - 140.0) < 1e-9 && std::abs(location->y - 160.0 / 3.0) < 1e-9,
            "locationInView did not include the Stationary touches"
        );
    };
    f.send(
        2,
        {contact(1, PointerPhase::Moved, {50, 50}),
         contact(2, PointerPhase::Moved, {70, 60}),
         contact(3, PointerPhase::Moved, {300, 50})}
    );
    require(observed, "The moved frame was not delivered");
    require(
        f.recognizer->calls_.size() == 2 && sameCall(f.recognizer->calls_[1], TouchPhase::Moved, {2}),
        "The recognizer received Stationary touches"
    );
    require(
        f.left->calls_.size() == 2 && sameCall(f.left->calls_[1], TouchPhase::Moved, {2}) &&
            f.right->calls_.size() == 1,
        "A responder received Stationary touches"
    );
    require(touches[1]->phase() == TouchPhase::Stationary, "The moved touch did not become Stationary again");

    // A frame in which nothing changed is not sent: the window records no touches event
    // (_lastTouchTimestamp) and nothing is called.
    require(f.dispatcher->lastTouchTimestamp() == 2, "The sent frame was not recorded");
    f.recognizer->observer_ = nullptr;
    f.send(
        3,
        {contact(1, PointerPhase::Moved, {50, 50}),
         contact(2, PointerPhase::Moved, {70, 60}),
         contact(3, PointerPhase::Moved, {300, 50})}
    );
    require(f.dispatcher->lastTouchTimestamp() == 2, "A frame of Stationary touches was sent");
    require(
        f.recognizer->calls_.size() == 2 && f.left->calls_.size() == 2 && f.right->calls_.size() == 1,
        "A frame of Stationary touches was delivered"
    );
}

void phasesArriveInUIKitOrder() {
    Fixture f;
    f.send(
        1,
        {contact(1, PointerPhase::Began, {50, 50}),
         contact(2, PointerPhase::Began, {60, 60}),
         contact(3, PointerPhase::Began, {70, 70})}
    );
    // Contact 1 moves, contact 2 lifts (it is missing from the frame), contact 3 is cancelled and
    // contact 4 begins.
    f.send(
        2,
        {contact(4, PointerPhase::Began, {80, 80}),
         contact(3, PointerPhase::Cancelled, {70, 70}),
         contact(1, PointerPhase::Moved, {55, 50})}
    );
    const auto &calls = f.recognizer->calls_;
    require(calls.size() == 5, "The recognizer did not receive one call per phase");
    require(
        sameCall(calls[1], TouchPhase::Began, {4}) && sameCall(calls[2], TouchPhase::Moved, {1}) &&
            sameCall(calls[3], TouchPhase::Ended, {2}) && sameCall(calls[4], TouchPhase::Cancelled, {3}),
        "The phases did not arrive in Began, Moved, Ended, Cancelled order"
    );
    const auto &views = f.left->calls_;
    require(
        views.size() == 5 && sameCall(views[1], TouchPhase::Began, {4}) &&
            sameCall(views[2], TouchPhase::Moved, {1}) && sameCall(views[3], TouchPhase::Ended, {2}) &&
            sameCall(views[4], TouchPhase::Cancelled, {3}),
        "The responder's phases did not arrive in UIKit's order"
    );
}

void locationsFollowUIKit() {
    {
        Fixture f;
        auto target = std::make_shared<uiui::View>();
        target->setFrame({10, 10, 100, 100});
        target->setUserInteractionEnabled(false);
        f.root->addSubview(target);
        require(
            f.recognizer->locationInView(target) == ipr::Point{} && f.recognizer->numberOfTouches() == 0,
            "A recognizer without touches did not report the zero point"
        );
        // In the target: (5, 5), (-0.5, -0.5), and (1, 1); centroid is (5.5 / 3, 5.5 / 3).
        f.send(
            1,
            {contact(1, PointerPhase::Began, {15, 15}, 2),
             contact(2, PointerPhase::Began, {9.5, 9.5}, 0),
             contact(3, PointerPhase::Began, {11, 11}, 1)}
        );
        const auto location = f.recognizer->locationInView(target);
        require(
            location && std::abs(location->x - 5.5 / 3.0) < 1e-9 && std::abs(location->y - 5.5 / 3.0) < 1e-9,
            "locationInView did not compute the touch centroid"
        );
        const auto first = f.recognizer->locationOfTouchInView(0, target);
        const auto second = f.recognizer->locationOfTouchInView(1, target);
        const auto third = f.recognizer->locationOfTouchInView(2, target);
        require(
            first && first->x == -0.5 && second && second->x == 1 && third && third->x == 5,
            "locationOfTouchInView did not order the touches by path index, unrounded"
        );
        bool threw = false;
        try {
            f.recognizer->locationOfTouchInView(3, target);
        } catch (const std::out_of_range &) {
            threw = true;
        }
        require(threw, "An index beyond the touch count did not throw");

        // An ended touch counts in its last frame.
        bool observed = false;
        f.recognizer->observer_ = [&](TouchPhase phase, const uiui::Touches &, const uiui::Event &) {
            if (phase == TouchPhase::Ended) {
                observed = true;
                require(f.recognizer->numberOfTouches() == 3, "The ended touch did not count in its frame");
            }
        };
        f.send(2, {contact(2, PointerPhase::Moved, {9.5, 9.5}), contact(3, PointerPhase::Moved, {11, 11})});
        require(observed, "The lifted touch did not end");
        f.recognizer->observer_ = nullptr;
        f.send(3, {contact(2, PointerPhase::Moved, {9.5, 10.5}), contact(3, PointerPhase::Moved, {11, 11})});
        require(f.recognizer->numberOfTouches() == 2, "The ended touch stayed after its frame");
    }
    {
        // Centroid of (-3, -3) and (-4, -4) is (-3.5, -3.5).
        Fixture f;
        auto target = std::make_shared<uiui::View>();
        target->setFrame({10, 10, 100, 100});
        target->setUserInteractionEnabled(false);
        f.root->addSubview(target);
        f.send(1, {contact(1, PointerPhase::Began, {7, 7}), contact(2, PointerPhase::Began, {6, 6})});
        const auto location = f.recognizer->locationInView(target);
        require(
            location && location->x == -3.5 && location->y == -3.5,
            "locationInView did not average negative coordinates"
        );
    }
}

// A touch whose pressure changes at the same location moves (UIKit compares the location, the pressure and
// other inputs).
void pressureChangeMovesATouch() {
    Fixture f;
    auto pressed = contact(1, PointerPhase::Began, {50, 50});
    pressed.pressure = 0.2;
    f.send(1, {pressed});
    pressed.phase = PointerPhase::Moved;
    pressed.pressure = 0.5;
    TouchPhase observed = TouchPhase::Stationary;
    f.recognizer->observer_ = [&](TouchPhase, const uiui::Touches &touches, const uiui::Event &) {
        observed = touches.front()->phase();
    };
    f.send(2, {pressed});
    require(
        f.recognizer->calls_.size() == 2 && sameCall(f.recognizer->calls_[1], TouchPhase::Moved, {1}) &&
            observed == TouchPhase::Moved && f.left->touches_.front()->force() == 0.5,
        "A pressure change did not move the touch"
    );
}

std::set<uint64_t> trackedEventIdentifiers(const uiui::GestureRecognizer &recognizer) {
    std::set<uint64_t> result;
    for (const auto &identifier : recognizer.node()->trackedEvents()) {
        if (identifier.kind == uiui::detail::GestureEventIdentifier::Kind::Event) {
            result.insert(identifier.value);
        }
    }
    return result;
}

// The window's touches event keeps its identifier across frames and across resets after a callback throws.
void touchesEventIdentifierIsStable() {
    Fixture f;
    f.send(1, {contact(1, PointerPhase::Began, {50, 50})});
    const auto first = trackedEventIdentifiers(*f.recognizer);
    require(first.size() == 1, "The recognizer did not track the touches event");
    f.send(2, {contact(1, PointerPhase::Moved, {60, 50})});
    f.send(3, {contact(1, PointerPhase::Moved, {70, 50}), contact(2, PointerPhase::Began, {80, 50})});
    require(trackedEventIdentifiers(*f.recognizer) == first, "A later frame tracked another event");
    f.right->observer_ = [](TouchPhase, const uiui::Touches &) { throw std::runtime_error("callback"); };
    bool threw = false;
    try {
        f.send(4, {contact(1, PointerPhase::Moved, {70, 50}), contact(3, PointerPhase::Began, {300, 50})});
    } catch (const std::runtime_error &) {
        threw = true;
    }
    require(threw, "The throwing callback did not propagate");
    f.right->observer_ = nullptr;
    auto observer = std::make_shared<RecordingGestureRecognizer>();
    f.left->addGestureRecognizer(observer);
    f.send(5, {contact(4, PointerPhase::Began, {50, 50})});
    require(
        trackedEventIdentifiers(*observer) == first, "The reset environment changed the event's identifier"
    );
}

// A recognizer that removes another recognizer and the touches' view during a batched call, and a view
// callback that removes the view of a later responder, leave delivery and lifetime intact.
void removalsDuringBatchedDelivery() {
    {
        auto root = std::make_shared<uiui::View>();
        root->setFrame({0, 0, 400, 400});
        auto view = std::make_shared<RecordingView>();
        view->setFrame({0, 0, 400, 400});
        view->setMultipleTouchEnabled(true);
        root->addSubview(view);
        auto first = std::make_shared<RecordingGestureRecognizer>();
        auto second = std::make_shared<RecordingGestureRecognizer>();
        root->addGestureRecognizer(first);
        root->addGestureRecognizer(second);
        std::weak_ptr<RecordingGestureRecognizer> weakSecond = second;
        std::weak_ptr<RecordingView> weakView = view;
        first->observer_ = [&](TouchPhase phase, const uiui::Touches &, const uiui::Event &) {
            if (phase == TouchPhase::Began) {
                root->removeGestureRecognizer(second);
                second.reset();
                view->removeFromSuperview();
                view.reset();
            }
        };
        auto dispatcher = uiui::EventDispatcher::create(root);
        dispatcher->dispatchTouches(
            {1, {contact(1, PointerPhase::Began, {10, 10}), contact(2, PointerPhase::Began, {20, 10})}}
        );
        require(weakSecond.expired() && weakView.expired(), "A removed object outlived the frame");
        dispatcher->dispatchTouches(
            {2, {contact(1, PointerPhase::Moved, {15, 10}), contact(2, PointerPhase::Moved, {25, 10})}}
        );
        require(
            first->calls_.size() == 2 && sameCall(first->calls_[1], TouchPhase::Moved, {1, 2}),
            "The remaining recognizer stopped receiving the touches"
        );
        dispatcher->dispatchTouches({3, {}});
        require(dispatcher->activePointerCount() == 0, "The touches outlived their contacts");
    }
    {
        Fixture f;
        f.left->observer_ = [&](TouchPhase phase, const uiui::Touches &) {
            if (phase == TouchPhase::Began && f.right) {
                f.right->removeFromSuperview();
                f.right.reset();
            }
        };
        f.send(1, {contact(1, PointerPhase::Began, {10, 10}), contact(2, PointerPhase::Began, {300, 10})});
        f.send(2, {contact(1, PointerPhase::Moved, {15, 10}), contact(2, PointerPhase::Moved, {305, 10})});
        f.send(3, {});
        require(f.dispatcher->activePointerCount() == 0, "A removed responder's touch outlived its contact");
        require(
            f.recognizer->calls_.back().phase == TouchPhase::Ended, "The recognizer did not receive the ends"
        );
    }
}

// The base location while the recognizer has its touches event, the origin (no driver) once it has reset.
void pinchLocationFollowsUIKit() {
    Fixture f;
    auto target = std::make_shared<uiui::View>();
    target->setFrame({10, 10, 100, 100});
    target->setUserInteractionEnabled(false);
    f.root->addSubview(target);
    auto pinch = std::make_shared<uiui::PinchGestureRecognizer>();
    f.root->addGestureRecognizer(pinch);
    f.send(1, {contact(1, PointerPhase::Began, {10.6, 10}), contact(2, PointerPhase::Began, {20.6, 10})});
    const auto during = pinch->locationInView(nullptr);
    require(
        during && std::abs(during->x - 15.6) < 1e-9 && std::abs(during->y - 10.0) < 1e-9,
        "Pinch did not report the base location"
    );
    f.send(2, {});
    require(pinch->state() == uiui::GestureState::Possible, "The pinch did not reset");
    const auto after = pinch->locationInView(target);
    require(after && after->x == -10 && after->y == -10, "The reset pinch did not report the origin");
}

// The digitizer that test input and playback use: every contact that is down is in each frame.
void digitizerReportsEveryContact() {
    uiui::testing::TouchDigitizer digitizer;
    auto frame = digitizer.frame({1, PointerPhase::Began, {10, 10}, 1});
    require(frame.timestamp == 1 && frame.contacts.size() == 1, "The first contact's frame is wrong");
    frame = digitizer.frame({2, PointerPhase::Began, {20, 20}, 2});
    require(
        frame.contacts.size() == 2 && frame.contacts[0].identifier == 1 &&
            frame.contacts[0].phase == PointerPhase::Moved &&
            frame.contacts[0].location == ipr::Point{10, 10} &&
            frame.contacts[1].phase == PointerPhase::Began,
        "A contact that was not sampled left the frame"
    );
    frame = digitizer.frame({1, PointerPhase::Ended, {12, 10}, 3});
    require(
        frame.contacts.size() == 2 && frame.contacts[0].identifier == 2 &&
            frame.contacts[1].identifier == 1 && frame.contacts[1].phase == PointerPhase::Ended,
        "A lifted contact was not reported once"
    );
    frame = digitizer.frame({2, PointerPhase::Moved, {25, 20}, 4});
    require(frame.contacts.size() == 1 && frame.contacts[0].identifier == 2, "A lifted contact stayed down");
}

// A scene frame reaches each window with the contacts it holds, in its coordinates; a contact missing
// from the frame ends in the window that holds it.
void sceneSplitsFramesByWindow() {
    auto scene = std::make_shared<uiui::WindowScene>();
    scene->setBounds({0, 0, 400, 400});
    std::vector<std::shared_ptr<RecordingView>> views;
    for (const double x : {0.0, 200.0}) {
        auto window = std::make_shared<uiui::Window>();
        window->setFrame({x, 0, 200, 400});
        auto view = std::make_shared<RecordingView>();
        view->setFrame({0, 0, 200, 400});
        window->addSubview(view);
        scene->addWindow(window);
        window->makeKeyAndVisible();
        views.push_back(view);
    }
    scene->update(1);
    scene->sendEvent(
        {2, {contact(1, PointerPhase::Began, {50, 50}), contact(2, PointerPhase::Began, {250, 50})}}
    );
    require(
        views[0]->calls_.size() == 1 && sameCall(views[0]->calls_[0], TouchPhase::Began, {1}) &&
            views[1]->calls_.size() == 1 && sameCall(views[1]->calls_[0], TouchPhase::Began, {2}),
        "The scene did not route each contact to the window it hit"
    );
    require(
        views[1]->touches_[0]->locationInView(views[1]) == ipr::Point{50, 50},
        "The contact was not converted to its window's coordinates"
    );
    scene->sendEvent({3, {contact(2, PointerPhase::Moved, {260, 50})}});
    require(
        views[0]->calls_.size() == 2 && sameCall(views[0]->calls_[1], TouchPhase::Ended, {1}) &&
            views[1]->calls_.size() == 2 && sameCall(views[1]->calls_[1], TouchPhase::Moved, {2}),
        "A contact missing from the scene frame did not end in its window"
    );
    scene->sendEvent({4, {}});
    require(
        views[1]->calls_.size() == 3 && sameCall(views[1]->calls_[2], TouchPhase::Ended, {2}),
        "An empty frame did not end the last contact"
    );
}

} // namespace

void exclusiveTouchHoldsTheWindow() {
    Fixture f;
    f.left->setExclusiveTouch(true);
    auto sibling = std::make_shared<RecordingGestureRecognizer>();
    f.right->addGestureRecognizer(sibling);
    f.send(1, {contact(11, PointerPhase::Began, {50, 50})});
    require(f.dispatcher->exclusiveTouchView() == f.left, "The first touch did not make its view exclusive");
    require(
        f.left->touches_.size() == 1 && f.left->touches_.front()->isFirstTouchForView(),
        "The exclusive touch is not its view's first touch"
    );
    // A touch elsewhere in the window reaches no view; only recognizers the exclusive view descends from
    // receive it.
    f.send(1.1, {contact(11, PointerPhase::Moved, {50, 50}), contact(12, PointerPhase::Began, {300, 50})});
    require(f.right->calls_.empty(), "A view received a touch while another view held the window");
    require(
        sibling->calls_.empty(), "A recognizer outside the exclusive view's ancestors received the touch"
    );
    require(
        !f.recognizer->calls_.empty() && sameCall(f.recognizer->calls_.back(), TouchPhase::Began, {12}),
        "The ancestor's recognizer did not receive the second touch"
    );
    // A further touch on the exclusive view is decided by multipleTouchEnabled alone, which the fixture's
    // left view enables: it reaches the view, and is not its first touch.
    f.send(
        1.2,
        {contact(11, PointerPhase::Moved, {50, 50}),
         contact(12, PointerPhase::Moved, {300, 50}),
         contact(13, PointerPhase::Began, {60, 60})}
    );
    require(
        f.left->touches_.size() == 2 && !f.left->touches_.back()->isFirstTouchForView(),
        "A further touch on the multiple-touch exclusive view did not reach it"
    );
    // The window stays exclusive until its last touch ends.
    f.send(1.3, {contact(12, PointerPhase::Moved, {300, 50}), contact(13, PointerPhase::Moved, {60, 60})});
    require(
        f.dispatcher->exclusiveTouchView() == f.left, "The window left exclusive touch with touches down"
    );
    f.send(1.4, {});
    require(
        !f.dispatcher->exclusiveTouchView(), "The window kept its exclusive view after its touches ended"
    );
    f.send(2, {contact(14, PointerPhase::Began, {300, 50})});
    require(
        !f.right->calls_.empty() && sameCall(f.right->calls_.back(), TouchPhase::Began, {14}),
        "The window did not return to ordinary delivery"
    );
    f.send(2.1, {});
}

// A touch that begins on an exclusive-touch view while the window has another touch reaches no view: since
// the other touch is outside the view, it is not added to the event either, so no recognizer receives it.
void exclusiveTouchAsSecondTouch() {
    Fixture f;
    f.left->setExclusiveTouch(true);
    f.send(1, {contact(21, PointerPhase::Began, {300, 50})});
    f.send(1.1, {contact(21, PointerPhase::Moved, {300, 50}), contact(22, PointerPhase::Began, {50, 50})});
    require(f.left->calls_.empty(), "The exclusive view received a touch while another touch was down");
    require(!f.dispatcher->exclusiveTouchView(), "A second touch made its view exclusive");
    for (const auto &call : f.recognizer->calls_) {
        require(
            std::find(call.identifiers.begin(), call.identifiers.end(), 22) == call.identifiers.end(),
            "A recognizer received the touch the exclusive view refused"
        );
    }
    f.send(1.2, {});
}

// The window retains its exclusive-touch view: a view removed mid-touch stays the window's exclusive view,
// and alive, until the window's touches end.
void exclusiveTouchViewRemovedMidTouch() {
    auto root = std::make_shared<uiui::View>();
    root->setFrame({0, 0, 400, 400});
    auto recognizer = std::make_shared<RecordingGestureRecognizer>();
    root->addGestureRecognizer(recognizer);
    auto exclusive = std::make_shared<RecordingView>();
    exclusive->setFrame({0, 0, 200, 400});
    exclusive->setExclusiveTouch(true);
    root->addSubview(exclusive);
    auto other = std::make_shared<RecordingView>();
    other->setFrame({200, 0, 200, 400});
    root->addSubview(other);
    const auto dispatcher = uiui::EventDispatcher::create(root);
    const std::weak_ptr<RecordingView> weakExclusive = exclusive;
    dispatcher->dispatchTouches({1, {contact(31, PointerPhase::Began, {50, 50})}});
    exclusive->removeFromSuperview();
    exclusive.reset();
    require(!weakExclusive.expired(), "The window did not retain its exclusive-touch view");
    // The root recognizer keeps the touch, so the window stays exclusive.
    dispatcher->dispatchTouches(
        {1.1, {contact(31, PointerPhase::Moved, {55, 50}), contact(32, PointerPhase::Began, {300, 50})}}
    );
    require(other->calls_.empty(), "A touch reached a view while the removed view held the window");
    dispatcher->dispatchTouches({1.2, {}});
    require(
        !dispatcher->exclusiveTouchView() && weakExclusive.expired(),
        "The removed exclusive view outlived the window's touches"
    );
}

void touchContinuationEndsExclusiveTouch() {
    Fixture f;
    f.left->setExclusiveTouch(true);
    f.send(1, {contact(41, PointerPhase::Began, {50, 50})});
    require(f.dispatcher->exclusiveTouchView() == f.left, "The touch did not make its view exclusive");
    f.right->setMultipleTouchEnabled(true);
    f.dispatcher->performTouchContinuation(f.right);
    require(!f.dispatcher->exclusiveTouchView(), "Touch continuation kept the exclusive-touch view");
    f.send(1.1, {contact(41, PointerPhase::Moved, {60, 50}), contact(42, PointerPhase::Began, {300, 60})});
    require(
        std::any_of(
            f.right->calls_.begin(),
            f.right->calls_.end(),
            [](const Call &call) { return sameCall(call, TouchPhase::Began, {42}); }
        ),
        "A new touch did not reach its view after the continuation"
    );
    f.send(1.2, {});
}

// A second touch on a subview of the exclusive-touch view reaches no view; it is offered to the
// recognizers of the containers the exclusive view descends from (the exclusive view and its ancestors),
// not to the subview's.
void exclusiveTouchSecondTouchOnDescendant() {
    Fixture f;
    f.left->setExclusiveTouch(true);
    auto child = std::make_shared<RecordingView>();
    child->setFrame({20, 20, 100, 100});
    f.left->addSubview(child);
    auto onChild = std::make_shared<RecordingGestureRecognizer>();
    child->addGestureRecognizer(onChild);
    auto onExclusive = std::make_shared<RecordingGestureRecognizer>();
    f.left->addGestureRecognizer(onExclusive);
    f.send(1, {contact(51, PointerPhase::Began, {150, 300})});
    require(f.dispatcher->exclusiveTouchView() == f.left, "The first touch did not make its view exclusive");
    f.send(1.1, {contact(51, PointerPhase::Moved, {150, 300}), contact(52, PointerPhase::Began, {50, 50})});
    require(child->calls_.empty(), "The subview received the second touch");
    require(onChild->calls_.empty(), "The subview's recognizer received the second touch");
    require(
        !onExclusive->calls_.empty() && sameCall(onExclusive->calls_.back(), TouchPhase::Began, {52}),
        "The exclusive view's recognizer did not receive the second touch"
    );
    f.send(1.2, {});
}

// In a window with a safe area, a touch outside it does not count toward the window's touches, neither as
// the new touch nor as an existing one.
void touchesOutsideTheSafeAreaDoNotCount() {
    auto scene = std::make_shared<uiui::WindowScene>();
    scene->setBounds({0, 0, 400, 400});
    scene->setSafeAreaInsets({50, 0, 0, 0});
    auto window = std::make_shared<uiui::Window>();
    window->setFrame({0, 0, 400, 400});
    scene->addWindow(window);
    window->makeKeyAndVisible();
    auto top = std::make_shared<RecordingView>();
    top->setFrame({0, 0, 400, 100});
    window->addSubview(top);
    auto exclusive = std::make_shared<RecordingView>();
    exclusive->setFrame({0, 100, 400, 300});
    exclusive->setExclusiveTouch(true);
    window->addSubview(exclusive);
    require(window->safeAreaInsets().top == 50, "The window has no safe area");
    const auto dispatcher = window->eventDispatcher();
    // A touch in the unsafe strip does not keep the exclusive view from claiming the window.
    window->sendEvent({1, {contact(61, PointerPhase::Began, {200, 20})}});
    window->sendEvent(
        {1.1, {contact(61, PointerPhase::Moved, {200, 20}), contact(62, PointerPhase::Began, {200, 200})}}
    );
    require(
        dispatcher->exclusiveTouchView() == exclusive && !exclusive->calls_.empty(),
        "A touch outside the safe area counted toward the window"
    );
    window->sendEvent({1.2, {}});
    require(!dispatcher->exclusiveTouchView(), "The window kept its exclusive view");
    // A touch inside the safe area does.
    window->sendEvent({2, {contact(63, PointerPhase::Began, {200, 70})}});
    window->sendEvent(
        {2.1, {contact(63, PointerPhase::Moved, {200, 70}), contact(64, PointerPhase::Began, {200, 200})}}
    );
    require(
        !dispatcher->exclusiveTouchView() && exclusive->calls_.size() == 2,
        "A touch inside the safe area did not count toward the window"
    );
    window->sendEvent({2.2, {}});
}

int main() {
    try {
        framesBatchContactsAndSkipStationaryTouches();
        phasesArriveInUIKitOrder();
        locationsFollowUIKit();
        pressureChangeMovesATouch();
        touchesEventIdentifierIsStable();
        removalsDuringBatchedDelivery();
        pinchLocationFollowsUIKit();
        digitizerReportsEveryContact();
        sceneSplitsFramesByWindow();
        exclusiveTouchHoldsTheWindow();
        exclusiveTouchAsSecondTouch();
        exclusiveTouchViewRemovedMidTouch();
        touchContinuationEndsExclusiveTouch();
        exclusiveTouchSecondTouchOnDescendant();
        touchesOutsideTheSafeAreaDoNotCount();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "Touch delivery tests passed\n";
    return 0;
}
