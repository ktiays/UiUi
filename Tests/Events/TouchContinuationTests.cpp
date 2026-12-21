//
//  Created by ktiays on 2026/11/8.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// Touch transfer and touch continuation, the timing of their scheduled deliveries and the ownership of the
// objects they retain.

#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Gestures/GestureRecognizer.h"
#include "UiUi/Gestures/Internal/GestureEnvironment.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include <functional>
#include <iostream>
#include <stdexcept>
#include "Tests/Support/GestureActions.h"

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
};

Call call(TouchPhase phase, const uiui::Touches &touches) {
    Call result{phase, {}};
    for (const auto &touch : touches) {
        result.identifiers.push_back(touch->identifier());
    }
    return result;
}

bool same(const Call &value, TouchPhase phase, const std::vector<uint64_t> &identifiers) {
    return value.phase == phase && value.identifiers == identifiers;
}

class RecordingView : public uiui::View {
    public:
    std::vector<Call> calls_;
    std::function<void(TouchPhase)> observer_;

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
        calls_.push_back(call(phase, touches));
        if (const auto observer = observer_) {
            observer(phase);
        }
    }
};

// Records every touches call and changes state only when told to. The phase each touch reports during
// the call is recorded with it.
class RecordingGestureRecognizer : public uiui::GestureRecognizer {
    public:
    explicit RecordingGestureRecognizer(bool supportsContinuation = true)
        : supportsContinuation_(supportsContinuation) {
        setCancelsTouchesInView(false);
        setDelaysTouchesEnded(false);
    }

    bool supportsTouchContinuation() const override {
        return supportsContinuation_;
    }

    void change(GestureState state) {
        setState(state);
    }

    std::vector<Call> calls_;
    std::vector<TouchPhase> reportedPhases_;

    protected:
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
        calls_.push_back(call(phase, touches));
        for (const auto &touch : touches) {
            reportedPhases_.push_back(touch->phase());
        }
    }

    bool supportsContinuation_;
};

uiui::TouchContact contact(uint64_t identifier, PointerPhase phase, ipr::Point location) {
    uiui::TouchContact value;
    value.identifier = identifier;
    value.phase = phase;
    value.location = location;
    return value;
}

// A root with a button-like view on its left half; the overlay a presentation adds covers the root.
struct Fixture {
    std::shared_ptr<uiui::View> root = std::make_shared<uiui::View>();
    std::shared_ptr<RecordingView> button = std::make_shared<RecordingView>();
    std::shared_ptr<RecordingView> other = std::make_shared<RecordingView>();
    std::shared_ptr<RecordingView> overlay = std::make_shared<RecordingView>();
    std::shared_ptr<uiui::EventDispatcher> dispatcher;

    Fixture() {
        root->setFrame({0, 0, 400, 400});
        button->setFrame({0, 0, 200, 400});
        button->setMultipleTouchEnabled(true);
        other->setFrame({200, 0, 200, 400});
        overlay->setFrame({0, 0, 400, 400});
        overlay->setMultipleTouchEnabled(true);
        root->addSubview(button);
        root->addSubview(other);
        dispatcher = uiui::EventDispatcher::create(root);
    }

    void send(double timestamp, std::vector<uiui::TouchContact> contacts) {
        dispatcher->dispatchTouches({timestamp, std::move(contacts)});
    }

    std::shared_ptr<uiui::Touch> touch(uint64_t identifier) const {
        for (const auto &candidate : dispatcher->touchesEvent()->allTouches()) {
            if (candidate->identifier() == identifier) {
                return candidate;
            }
        }
        return nullptr;
    }
};

// Source receives touchesEnded (not touchesCancelled) and the receiver gets touchesBegan when the
// continuation actions run: not at the call, not at an update that leaves the coordinator without
// work, but at the start of the next frame. Later moves reach the receiver only.
void transferWithinOneWindow() {
    Fixture f;
    auto source = std::make_shared<RecordingGestureRecognizer>();
    auto receiver = std::make_shared<RecordingGestureRecognizer>();
    f.button->addGestureRecognizer(source);
    f.other->addGestureRecognizer(receiver);
    f.send(1, {contact(1, PointerPhase::Began, {50, 50})});
    f.send(1.1, {contact(1, PointerPhase::Moved, {60, 50})});
    require(source->calls_.size() == 2, "The source did not receive the touch");
    receiver->transferTouchesFromGestureRecognizer(source);
    require(source->calls_.size() == 2 && receiver->calls_.empty(), "The transfer delivered at once");
    f.dispatcher->update(1.15);
    require(source->calls_.size() == 2 && receiver->calls_.empty(), "An idle update ran the deliveries");
    f.send(1.2, {contact(1, PointerPhase::Moved, {70, 50})});
    require(
        source->calls_.size() == 3 && same(source->calls_[2], TouchPhase::Ended, {1}),
        "The source did not receive touchesEnded for the transferred touch"
    );
    require(source->reportedPhases_.back() == TouchPhase::Ended, "The source's touch did not read Ended");
    require(
        receiver->calls_.size() == 2 && same(receiver->calls_[0], TouchPhase::Began, {1}) &&
            same(receiver->calls_[1], TouchPhase::Moved, {1}),
        "The receiver did not receive touchesBegan and then the frame's move"
    );
    require(
        receiver->reportedPhases_.front() == TouchPhase::Began, "The receiver's touch did not read Began"
    );
    require(f.touch(1)->phase() == TouchPhase::Stationary, "The touch's phase was not restored");
    f.send(1.3, {contact(1, PointerPhase::Moved, {80, 50})});
    f.send(1.4, {});
    require(source->calls_.size() == 3, "The source kept receiving the transferred touch");
    require(
        receiver->calls_.size() == 4 && same(receiver->calls_[3], TouchPhase::Ended, {1}),
        "The receiver did not receive the touch's later phases"
    );
    require(f.button->calls_.size() == 5, "The transfer changed what the touch's view receives");
}

// A receiver whose class does not support touch continuation, or one that already tracks the
// touch, is scheduled nothing; the source still ends its touch (_removeTouch:forEvent: comes first).
void transferToAnIneligibleReceiver() {
    Fixture f;
    auto source = std::make_shared<RecordingGestureRecognizer>();
    auto refusing = std::make_shared<RecordingGestureRecognizer>(false);
    f.button->addGestureRecognizer(source);
    f.other->addGestureRecognizer(refusing);
    f.send(1, {contact(1, PointerPhase::Began, {50, 50})});
    refusing->transferTouchesFromGestureRecognizer(source);
    f.send(1.1, {contact(1, PointerPhase::Moved, {60, 50})});
    require(
        source->calls_.size() == 2 && same(source->calls_[1], TouchPhase::Ended, {1}),
        "The source did not end its transferred touch"
    );
    require(refusing->calls_.empty(), "A receiver without touch continuation received the touch");

    Fixture g;
    auto first = std::make_shared<RecordingGestureRecognizer>();
    auto holder = std::make_shared<RecordingGestureRecognizer>();
    g.button->addGestureRecognizer(first);
    g.button->addGestureRecognizer(holder);
    g.send(1, {contact(2, PointerPhase::Began, {50, 50})});
    holder->transferTouchesFromGestureRecognizer(first);
    g.send(1.1, {contact(2, PointerPhase::Moved, {60, 50})});
    require(
        holder->calls_.size() == 2 && same(holder->calls_[0], TouchPhase::Began, {2}) &&
            same(holder->calls_[1], TouchPhase::Moved, {2}),
        "A receiver that tracked the touch was offered it again"
    );
    require(
        first->calls_.size() == 2 && same(first->calls_[1], TouchPhase::Ended, {2}),
        "The source did not end the touch it gave away"
    );
}

// One delivery per recognizer: a later schedule replaces the earlier one.
void laterScheduleReplacesTheEarlier() {
    Fixture f;
    auto recognizer = std::make_shared<RecordingGestureRecognizer>();
    f.button->addGestureRecognizer(recognizer);
    f.send(1, {contact(3, PointerPhase::Began, {50, 50})});
    auto *environment = f.dispatcher->touchesEvent()->gestureEnvironment();
    std::vector<int> ran;
    environment->scheduleTouchContinuationDeliveryForGestureRecognizer(
        recognizer, [&](uiui::GestureRecognizer &) { ran.push_back(1); }
    );
    environment->scheduleTouchContinuationDeliveryForGestureRecognizer(
        recognizer, [&](uiui::GestureRecognizer &) { ran.push_back(2); }
    );
    f.send(1.1, {contact(3, PointerPhase::Moved, {60, 50})});
    require(ran == std::vector<int>{2}, "Both schedules for one recognizer ran");
    f.send(1.2, {contact(3, PointerPhase::Moved, {70, 50})});
    require(ran == std::vector<int>{2}, "A delivery ran twice");

    // Transfer in both directions before the actions run: each recognizer keeps its last schedule.
    Fixture g;
    auto left = std::make_shared<RecordingGestureRecognizer>();
    auto right = std::make_shared<RecordingGestureRecognizer>();
    g.button->addGestureRecognizer(left);
    g.other->addGestureRecognizer(right);
    g.send(1, {contact(4, PointerPhase::Began, {50, 50})});
    right->transferTouchesFromGestureRecognizer(left);
    g.send(1.1, {contact(4, PointerPhase::Moved, {60, 50})});
    require(
        left->calls_.size() == 2 && same(left->calls_.back(), TouchPhase::Ended, {4}),
        "The source did not end"
    );
    require(right->calls_.size() == 2, "The receiver did not begin and move");
}

// A held touch continued into an overlay: recognizers without keepTouchesOnContinuation are
// cancelled, a kept one sees nothing and goes on receiving the touch, the old view receives one
// touchesCancelled at once, the touch's responder becomes the overlay, which receives touchesMoved without
// touchesBegan, recognizers from the overlay up that support continuation begin, a tap does not, and a
// recognizer cancelled during continuation is not collected again.
void continuationIntoAnOverlay() {
    Fixture f;
    auto cancelled = std::make_shared<RecordingGestureRecognizer>();
    auto kept = std::make_shared<RecordingGestureRecognizer>();
    kept->setKeepTouchesOnContinuation(true);
    auto ancestor = std::make_shared<RecordingGestureRecognizer>();
    f.button->addGestureRecognizer(cancelled);
    f.button->addGestureRecognizer(kept);
    f.root->addGestureRecognizer(ancestor);
    f.send(1, {contact(5, PointerPhase::Began, {50, 50})});
    f.send(1.1, {contact(5, PointerPhase::Moved, {60, 50})});
    f.send(1.2, {contact(5, PointerPhase::Moved, {60, 50})});
    require(f.button->calls_.size() == 2, "The button did not track the touch");

    auto continued = std::make_shared<RecordingGestureRecognizer>();
    auto tap = std::make_shared<uiui::TapGestureRecognizer>();
    bool tapped = false;
    const auto tapTarget = uiui::testing::addAction(tap, [&](auto) { tapped = true; });
    f.overlay->addGestureRecognizer(continued);
    f.overlay->addGestureRecognizer(tap);
    f.root->addSubview(f.overlay);
    f.dispatcher->performTouchContinuation(f.overlay);
    require(
        f.button->calls_.size() == 3 && same(f.button->calls_[2], TouchPhase::Cancelled, {5}),
        "The old view did not receive one touchesCancelled"
    );
    require(f.touch(5)->view() == f.overlay, "The touch's responder is not the overlay");
    require(f.touch(5)->phase() == TouchPhase::Stationary, "The touch's phase was not restored");
    require(
        cancelled->calls_.size() == 2 && kept->calls_.size() == 2 && ancestor->calls_.size() == 2 &&
            continued->calls_.empty(),
        "A recognizer was called before the continuation actions ran"
    );

    f.send(1.3, {contact(5, PointerPhase::Moved, {70, 50})});
    require(
        cancelled->calls_.size() == 3 && same(cancelled->calls_[2], TouchPhase::Cancelled, {5}),
        "The recognizer without keepTouchesOnContinuation was not cancelled"
    );
    require(
        cancelled->reportedPhases_.back() == TouchPhase::Cancelled,
        "The cancelled touch did not read Cancelled"
    );
    require(
        ancestor->calls_.size() == 3 && same(ancestor->calls_[2], TouchPhase::Cancelled, {5}),
        "The ancestor's recognizer was collected again instead of being cancelled"
    );
    require(
        kept->calls_.size() == 3 && same(kept->calls_[2], TouchPhase::Moved, {5}),
        "The kept recognizer did not go on receiving the touch"
    );
    require(
        continued->calls_.size() == 2 && same(continued->calls_[0], TouchPhase::Began, {5}) &&
            same(continued->calls_[1], TouchPhase::Moved, {5}),
        "The overlay's recognizer did not begin with the continued touch"
    );
    const auto touch = f.touch(5);
    const auto recognizers = touch->gestureRecognizers();
    require(
        std::find(recognizers.begin(), recognizers.end(), tap) == recognizers.end(),
        "The tap recognizer was collected for the continued touch"
    );
    require(
        f.overlay->calls_.size() == 1 && same(f.overlay->calls_[0], TouchPhase::Moved, {5}),
        "The overlay did not receive touchesMoved without touchesBegan"
    );
    require(f.button->calls_.size() == 3, "The old view received the touch after its cancellation");
    f.send(1.4, {});
    require(
        f.overlay->calls_.size() == 2 && same(f.overlay->calls_[1], TouchPhase::Ended, {5}),
        "The overlay did not receive the touch's end"
    );
    require(!tapped && f.button->calls_.size() == 3, "The continued touch reached the tap or the old view");
}

// Every touch of the event is continued. The overlay's recognizer is scheduled once per touch
// and keeps the last schedule, so its touchesBegan carries the last continued touch; the other touch is in
// its set and reaches it from the next frame on.
void everyHeldTouchContinues() {
    Fixture f;
    f.send(1, {contact(6, PointerPhase::Began, {50, 50}), contact(7, PointerPhase::Began, {100, 50})});
    auto continued = std::make_shared<RecordingGestureRecognizer>();
    f.overlay->addGestureRecognizer(continued);
    f.root->addSubview(f.overlay);
    f.dispatcher->performTouchContinuation(f.overlay);
    require(
        f.button->calls_.size() == 2 && same(f.button->calls_[1], TouchPhase::Cancelled, {6, 7}),
        "The old view did not receive one touchesCancelled with both touches"
    );
    require(f.touch(6)->view() == f.overlay && f.touch(7)->view() == f.overlay, "A touch was not continued");
    f.send(1.1, {contact(6, PointerPhase::Moved, {55, 50}), contact(7, PointerPhase::Moved, {105, 50})});
    require(
        continued->calls_.size() == 2 && same(continued->calls_[0], TouchPhase::Began, {7}) &&
            same(continued->calls_[1], TouchPhase::Moved, {6, 7}),
        "The overlay's recognizer did not receive the continued touches"
    );
    require(
        f.overlay->calls_.size() == 1 && same(f.overlay->calls_[0], TouchPhase::Moved, {6, 7}),
        "The overlay did not receive both touches"
    );
}

class FailingOnCancellationRecognizer : public RecordingGestureRecognizer {
    protected:
    void touchesCancelled(const uiui::Touches &touches, const uiui::Event &event) override {
        RecordingGestureRecognizer::touchesCancelled(touches, event);
        change(GestureState::Failed);
    }
};

void delayedTouchIsNotCancelledInItsView() {
    Fixture f;
    auto delaying = std::make_shared<RecordingGestureRecognizer>();
    delaying->setDelaysTouchesBegan(true);
    f.button->addGestureRecognizer(delaying);
    f.send(1, {contact(8, PointerPhase::Began, {50, 50})});
    require(f.touch(8)->isDelayed() && f.button->calls_.empty(), "The touch was not delayed");
    f.root->addSubview(f.overlay);
    f.dispatcher->performTouchContinuation(f.overlay);
    require(f.button->calls_.empty(), "The delayed touch's view received touchesCancelled");
    require(f.touch(8)->view() == f.overlay, "The delayed touch was not continued");

    Fixture g;
    auto failing = std::make_shared<FailingOnCancellationRecognizer>();
    failing->setDelaysTouchesBegan(true);
    g.button->addGestureRecognizer(failing);
    g.send(1, {contact(9, PointerPhase::Began, {50, 50})});
    g.root->addSubview(g.overlay);
    g.dispatcher->performTouchContinuation(g.overlay);
    require(g.button->calls_.empty(), "The delayed touch's view received touchesCancelled");
    g.send(1.1, {contact(9, PointerPhase::Moved, {60, 50})});
    require(
        failing->calls_.size() == 2 && same(failing->calls_[1], TouchPhase::Cancelled, {9}),
        "The delaying recognizer was not cancelled by the continuation"
    );
    require(
        g.button->calls_.size() == 2 && same(g.button->calls_[0], TouchPhase::Began, {9}) &&
            same(g.button->calls_[1], TouchPhase::Moved, {9}),
        "The released touch did not reach the old view as its saved began and its catch-up move"
    );
    require(
        g.overlay->calls_.size() == 1 && same(g.overlay->calls_[0], TouchPhase::Moved, {9}),
        "The overlay did not receive the frame's move"
    );
    require(g.touch(9)->view() == g.overlay, "The released touch lost its new responder");
    g.send(1.2, {});
    require(g.button->calls_.size() == 2, "The old view received the touch's end");
    require(
        g.overlay->calls_.size() == 2 && same(g.overlay->calls_[1], TouchPhase::Ended, {9}),
        "The overlay did not receive the touch's end"
    );
}

// A null override view re-hit-tests each touch at its location.
void continuationWithoutOverrideRehitTests() {
    Fixture f;
    f.send(1, {contact(9, PointerPhase::Began, {50, 50})});
    f.button->setUserInteractionEnabled(false);
    f.dispatcher->performTouchContinuation(nullptr);
    require(f.touch(9)->view() == f.root, "The touch was not re-hit-tested");
    require(
        f.button->calls_.size() == 2 && same(f.button->calls_[1], TouchPhase::Cancelled, {9}),
        "The old view was not cancelled"
    );
}

// The override view removed during the old view's touchesCancelled, a recognizer released
// between scheduling and running its delivery, and the dispatcher released with deliveries scheduled.
void ownershipDuringContinuation() {
    {
        Fixture f;
        f.send(1, {contact(10, PointerPhase::Began, {50, 50})});
        f.root->addSubview(f.overlay);
        f.button->observer_ = [&](TouchPhase phase) {
            if (phase == TouchPhase::Cancelled) {
                f.overlay->removeFromSuperview();
            }
        };
        f.dispatcher->performTouchContinuation(f.overlay);
        f.send(1.1, {contact(10, PointerPhase::Moved, {60, 50})});
        f.send(1.2, {});
        require(f.button->calls_.size() == 2, "The old view received the touch after its cancellation");
    }
    {
        Fixture f;
        auto source = std::make_shared<RecordingGestureRecognizer>();
        f.button->addGestureRecognizer(source);
        f.send(1, {contact(11, PointerPhase::Began, {50, 50})});
        auto receiver = std::make_shared<RecordingGestureRecognizer>();
        f.other->addGestureRecognizer(receiver);
        receiver->transferTouchesFromGestureRecognizer(source);
        std::weak_ptr<RecordingGestureRecognizer> weakReceiver = receiver;
        std::weak_ptr<RecordingGestureRecognizer> weakSource = source;
        f.other->removeGestureRecognizer(receiver);
        f.button->removeGestureRecognizer(source);
        receiver.reset();
        source.reset();
        require(!weakReceiver.expired(), "The scheduled delivery did not retain its recognizer");
        f.send(1.1, {contact(11, PointerPhase::Moved, {60, 50})});
        f.send(1.2, {});
        require(weakReceiver.expired() && weakSource.expired(), "A delivered recognizer was not released");
    }
    {
        auto f = std::make_unique<Fixture>();
        auto source = std::make_shared<RecordingGestureRecognizer>();
        f->button->addGestureRecognizer(source);
        f->send(1, {contact(12, PointerPhase::Began, {50, 50})});
        auto receiver = std::make_shared<RecordingGestureRecognizer>();
        f->other->addGestureRecognizer(receiver);
        receiver->transferTouchesFromGestureRecognizer(source);
        std::weak_ptr<RecordingGestureRecognizer> weakReceiver = receiver;
        f->other->removeGestureRecognizer(receiver);
        receiver.reset();
        f.reset();
        require(weakReceiver.expired(), "The released dispatcher kept a scheduled recognizer");
        require(source->calls_.size() == 1, "A delivery ran when its dispatcher was released");
    }
}

// Recognizers in different windows' touches events cannot transfer touches (UIKit asserts).
void transferAcrossTouchesEventsThrows() {
    Fixture f;
    Fixture g;
    auto source = std::make_shared<RecordingGestureRecognizer>();
    auto receiver = std::make_shared<RecordingGestureRecognizer>();
    f.button->addGestureRecognizer(source);
    g.button->addGestureRecognizer(receiver);
    bool threw = false;
    try {
        receiver->transferTouchesFromGestureRecognizer(source);
    } catch (const std::logic_error &) {
        threw = true;
    }
    require(threw, "A transfer between touches events did not throw");
}

} // namespace

int main() {
    try {
        transferWithinOneWindow();
        transferToAnIneligibleReceiver();
        laterScheduleReplacesTheEarlier();
        continuationIntoAnOverlay();
        everyHeldTouchContinues();
        delayedTouchIsNotCancelledInItsView();
        continuationWithoutOverrideRehitTests();
        ownershipDuringContinuation();
        transferAcrossTouchesEventsThrows();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "Touch continuation tests passed\n";
    return 0;
}
