//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Application/Application.h"
#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Views/Control/Control.h"
#include "UiUi/Views/SegmentedControl/SegmentedControl.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "UiUi/Gestures/PinchGestureRecognizer/PinchGestureRecognizer.h"
#include <iostream>
#include <stdexcept>
#include "Tests/Support/TouchInput.h"
#include "Tests/Support/GestureActions.h"

using namespace uiui;

namespace {
void require(bool value, const char *message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

struct Recorder : View {
    std::vector<TouchPhase> phases_;
    std::shared_ptr<Touch> touch_;
    ipr::Point previous_;
    size_t allCount_ = 0;
    int keys_ = 0;
    int actions_ = 0;
    bool forward_ = false;
    bool allowResign_ = true;
    std::function<void()> onBegin_;

    bool canBecomeFirstResponder() const override {
        return true;
    }

    bool canResignFirstResponder() const override {
        return allowResign_;
    }

    bool handleKeyEvent(const KeyEvent &) override {
        ++keys_;
        return true;
    }

    bool canPerformAction(std::string_view action, const std::shared_ptr<Responder> &) const override {
        return action == "activate";
    }

    void performAction(std::string_view, const std::shared_ptr<Responder> &, const Event *) override {
        ++actions_;
    }

    void record(const Touches &touches, const Event &event) {
        require(touches.size() == 1, "Changed contact set is incorrect");
        if (touch_ && touch_->identifier() == touches.front()->identifier()) {
            require(touch_ == touches.front(), "Touch identity changed");
        }
        touch_ = touches.front();
        phases_.push_back(touch_->phase());
        previous_ = touch_->previousLocationInView(shared_from_this()).value_or(ipr::Point{-1, -1});
        allCount_ = event.allTouches().size();
    }

    void touchesBegan(const Touches &touches, const Event &event) override {
        record(touches, event);
        if (onBegin_) {
            onBegin_();
        }
        if (forward_) {
            View::touchesBegan(touches, event);
        }
    }

    void touchesMoved(const Touches &touches, const Event &event) override {
        record(touches, event);
    }

    void touchesEnded(const Touches &touches, const Event &event) override {
        record(touches, event);
    }

    // Cancelling every touch sends the touches event once, so a responder receives one touchesCancelled
    // with all of its touches.
    void touchesCancelled(const Touches &touches, const Event &event) override {
        for (const auto &touch : touches) {
            record({touch}, event);
        }
    }
};

struct Controller : ViewController {
    int began_ = 0;

    void touchesBegan(const Touches &touches, const Event &event) override {
        ++began_;
        Responder::touchesBegan(touches, event);
    }
};

struct Fixture {
    std::shared_ptr<Application> app = std::make_shared<Application>();
    std::shared_ptr<WindowScene> scene = std::make_shared<WindowScene>();
    std::shared_ptr<Window> window = std::make_shared<Window>();
    std::shared_ptr<Recorder> view = std::make_shared<Recorder>();

    Fixture() {
        scene->setBounds({0, 0, 400, 400});
        window->setFrame({0, 0, 400, 400});
        view->setFrame({20, 30, 100, 100});
        window->addSubview(view);
        scene->addWindow(window);
        window->makeKeyAndVisible();
        app->addScene(scene);
    }

    void send(uint64_t id, PointerPhase phase, ipr::Point point = {40, 50}, double time = 1) {
        uiui::testing::sendTouch(app, {id, phase, point, time}, scene);
    }
};

void responderAndTouch() {
    Fixture f;
    auto controller = std::make_shared<Controller>();
    auto root = std::make_shared<View>();
    controller->setView(root);
    f.window->setRootViewController(controller);
    root->addSubview(f.view);
    f.send(1, PointerPhase::Began);
    require(
        f.view->touch_->view() == f.view && f.view->touch_->window() == f.window, "Touch ownership incorrect"
    );
    require(
        f.view->touch_->locationInView(f.view) == ipr::Point{20, 20}, "Touch coordinate conversion incorrect"
    );
    require(controller->began_ == 0, "Touch callback was broadcast automatically");
    require(
        root->nextResponder() == controller && controller->nextResponder() == f.window,
        "Controller responder chain missing"
    );
    require(
        f.window->nextResponder() == f.scene && f.scene->nextResponder() == f.app,
        "Scene or application responder missing"
    );
    auto touch = f.view->touch_;
    f.send(1, PointerPhase::Moved, {300, 300}, 1.1);
    require(
        f.view->touch_ == touch && f.view->previous_ == ipr::Point{20, 20},
        "Capture or previous location lost"
    );
    f.send(1, PointerPhase::Ended, {300, 300}, 1.2);
    f.view->forward_ = true;
    f.send(2, PointerPhase::Began, {40, 50}, 2);
    require(controller->began_ == 1, "Explicit forwarding skipped controller");
    // A view that leaves its window receives no cancellation: its touch leaves the touches event and loses
    // its view.
    const auto touchOfRemovedView = f.view->touch_;
    const auto phases = f.view->phases_.size();
    f.view->removeFromSuperview();
    f.scene->update(2.1);
    require(
        f.view->phases_.size() == phases && !touchOfRemovedView->view(),
        "A view that left its window received a callback or kept its touch"
    );
    f.send(2, PointerPhase::Ended, {40, 50}, 2.2);
    require(f.view->phases_.size() == phases, "A cleared touch reached its former view");
    require(root->bounds().size == f.window->bounds().size, "Controller root layout not applied");
}

void capturedForwardingAndCustomGesture() {
    struct Parent : View {
        int cancelled_ = 0;

        void touchesCancelled(const Touches &, const Event &) override {
            ++cancelled_;
        }
    };

    struct Child : View {
        int began_ = 0;

        void touchesBegan(const Touches &touches, const Event &event) override {
            ++began_;
            View::touchesBegan(touches, event);
        }
    };

    struct CustomGesture : GestureRecognizer {
        std::shared_ptr<Touch> first_;
        int began_ = 0;

        void touchesBegan(const Touches &touches, const Event &event) override {
            first_ = touches.front();
            ++began_;
            require(event.allTouches().size() == 1, "Custom gesture is missing event contacts");
        }

        void touchesEnded(const Touches &touches, const Event &) override {
            require(touches.front() == first_, "Custom gesture touch identity changed");
            setState(GestureState::Recognized);
        }
    };

    Fixture f;
    f.view->removeFromSuperview();
    auto parent = std::make_shared<Parent>();
    auto child = std::make_shared<Child>();
    parent->setFrame({0, 0, 200, 200});
    child->setFrame({0, 0, 100, 100});
    parent->addSubview(child);
    f.window->addSubview(parent);
    f.send(1, PointerPhase::Began);
    // The removed child's touch leaves the event without a callback, so nothing is forwarded to the
    // parent.
    child->removeFromSuperview();
    f.scene->update(1.1);
    require(parent->cancelled_ == 0, "Removal sent the forwarding route a callback");
    f.send(1, PointerPhase::Ended, {40, 50}, 1.2);
    parent->addSubview(child);
    auto gesture = std::make_shared<CustomGesture>();
    child->addGestureRecognizer(gesture);
    int actions = 0;
    const auto gestureTarget = uiui::testing::addAction(gesture, [&](auto) { ++actions; });
    f.send(2, PointerPhase::Began, {40, 50}, 2);
    f.send(2, PointerPhase::Ended, {40, 50}, 2.1);
    require(
        actions == 1 && gesture->began_ == 1 && parent->cancelled_ == 1,
        "Touch-based recognizer did not arbitrate and cancel view delivery"
    );
}

void firstResponderAndActions() {
    Fixture f;
    auto second = std::make_shared<Recorder>();
    second->setFrame({150, 30, 100, 100});
    f.window->addSubview(second);
    require(f.view->becomeFirstResponder(), "Could not become first responder");
    f.send(1, PointerPhase::Began, {170, 50});
    require(
        f.scene->dispatchKey({Key::Space}) && f.view->keys_ == 1 && second->keys_ == 0,
        "Touch stole keyboard focus"
    );
    f.view->allowResign_ = false;
    require(!second->becomeFirstResponder() && f.view->isFirstResponder(), "Resignation refusal ignored");
    f.view->allowResign_ = true;
    require(
        second->becomeFirstResponder() && !f.view->isFirstResponder(), "First responder transition failed"
    );
    auto control = std::make_shared<Control>();
    control->setFrame({0, 200, 100, 100});
    f.window->addSubview(control);
    control->addTarget(nullptr, "activate", ControlEvent::ValueChanged);
    control->sendActionsForControlEvents(ControlEvent::ValueChanged);
    require(second->actions_ == 1, "Nil target did not start at first responder");
    control->addTarget(f.view, "activate", ControlEvent::TouchDown);
    control->sendActionsForControlEvents(ControlEvent::TouchDown);
    require(f.view->actions_ == 1, "Explicit target not called");
    second->removeFromSuperview();
    require(!f.window->firstResponder(), "Detached responder kept focus");
    f.window->addSubview(second);
    require(!second->isFirstResponder(), "Reattachment restored stale focus");
    auto ordinary = std::make_shared<View>();
    f.window->addSubview(ordinary);
    require(!ordinary->becomeFirstResponder(), "Ordinary view accepted first responder by default");
}

void windowsAndLifetime() {
    Fixture f;
    auto overlay = std::make_shared<Window>();
    overlay->setFrame({30, 40, 150, 150});
    overlay->setWindowLevel(Window::AlertLevel);
    auto content = std::make_shared<Recorder>();
    content->setFrame({0, 0, 150, 150});
    overlay->addSubview(content);
    f.scene->addWindow(overlay);
    overlay->setHidden(false);
    require(f.scene->keyWindow() == f.window, "Showing overlay stole key window");
    f.send(1, PointerPhase::Began);
    require(content->phases_.size() == 1 && f.view->phases_.empty(), "Overlay did not isolate hit testing");
    require(content->touch_->locationInView(content) == ipr::Point{10, 10}, "Window coordinates incorrect");
    overlay->setWindowLevel(-1);
    f.send(1, PointerPhase::Moved, {390, 390}, 1.1);
    require(content->phases_.back() == TouchPhase::Moved, "Window capture changed after ordering");
    f.send(2, PointerPhase::Began, {40, 50}, 1.2);
    require(f.view->phases_.size() == 1, "Level ordering not reflected in input");
    auto layers = f.scene->layer()->sublayers();
    require(layers.back() == f.window->layer(), "Layer ordering differs from input ordering");
    overlay->makeKeyWindow();
    require(f.scene->keyWindow() == overlay, "Key window transition failed");
    overlay->setHidden(true);
    require(
        content->phases_.back() == TouchPhase::Cancelled && !f.scene->keyWindow(),
        "Hidden window did not cancel or resign key"
    );
    bool rejected = false;
    try {
        f.window->addSubview(overlay);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    require(rejected, "A window was inserted as an ordinary subview");
    const auto retainedLayer = overlay->layer();
    std::weak_ptr<Window> weakWindow = overlay;
    auto retainedDispatcher = overlay->eventDispatcher();
    f.scene->removeWindow(overlay);
    overlay.reset();
    require(weakWindow.expired() && !retainedLayer->superlayer(), "Window or dispatcher ownership cycle");
    uiui::testing::sendTouch(retainedDispatcher, {99, PointerPhase::Began, {0, 0}});
    require(retainedDispatcher->activePointerCount() == 0, "Expired window accepted input");
}

void multipleTouchesAndReentrancy() {
    Fixture f;
    auto pinch = std::make_shared<PinchGestureRecognizer>();
    pinch->setCancelsTouchesInView(false);
    f.view->addGestureRecognizer(pinch);
    f.send(1, PointerPhase::Began);
    f.send(2, PointerPhase::Began, {80, 50}, 1.01);
    require(f.view->phases_.size() == 1, "Single-touch view received additional begin");
    f.send(2, PointerPhase::Moved, {100, 50}, 1.02);
    require(
        pinch->state() == GestureState::Began || pinch->state() == GestureState::Changed,
        "View touch policy disabled multi-touch recognition"
    );
    f.scene->cancelAllPointers();
    f.view->removeGestureRecognizer(pinch);
    f.view->setMultipleTouchEnabled(true);
    f.send(3, PointerPhase::Began, {40, 50}, 2);
    f.send(4, PointerPhase::Began, {80, 50}, 2.01);
    require(f.view->allCount_ == 2, "Event did not expose all active contacts");
    f.scene->cancelAllPointers();
    f.view->onBegin_ = [&] { f.send(5, PointerPhase::Ended, {40, 50}, 3.1); };
    f.send(5, PointerPhase::Began, {40, 50}, 3);
    require(
        f.view->phases_.back() == TouchPhase::Ended && f.window->eventDispatcher()->activePointerCount() == 0,
        "Nested scene input was not serialized"
    );
}

struct TrackingControl : Control {
    std::vector<int> tracking_;

    bool beginTracking(const std::shared_ptr<Touch> &, const Event &) override {
        tracking_.push_back(1);
        return true;
    }

    bool continueTracking(const std::shared_ptr<Touch> &, const Event &) override {
        tracking_.push_back(2);
        return true;
    }

    void endTracking(const std::shared_ptr<Touch> &, const Event &) override {
        tracking_.push_back(3);
    }

    void cancelTracking(const Event *event) override {
        tracking_.push_back(4);
        Control::cancelTracking(event);
    }
};

void controlTracking() {
    Fixture f;
    auto control = std::make_shared<TrackingControl>();
    control->setFrame({0, 0, 100, 100});
    f.window->addSubview(control);
    int down = 0, up = 0, outside = 0, cancel = 0, dragExit = 0;
    control->addAction([&](auto) { ++down; }, ControlEvent::TouchDown);
    control->addAction([&](auto) { ++up; }, ControlEvent::TouchUpInside);
    control->addAction([&](auto) { ++outside; }, ControlEvent::TouchUpOutside);
    control->addAction([&](auto) { ++cancel; }, ControlEvent::TouchCancel);
    control->addAction([&](auto) { ++dragExit; }, ControlEvent::TouchDragExit);
    f.send(1, PointerPhase::Began);
    f.send(1, PointerPhase::Moved, {200, 200}, 1.1);
    f.send(1, PointerPhase::Ended, {200, 200}, 1.2);
    require(down == 1 && up == 0 && outside == 1 && dragExit == 1, "Control events are incorrect");
    require(control->tracking_ == std::vector<int>{1, 2, 3}, "Tracking callbacks are incorrect");
    f.send(2, PointerPhase::Began, {40, 50}, 2);
    control->setEnabled(false);
    require(
        cancel == 0 && control->isTracking() && control->isHighlighted(),
        "Disabling the control ended tracking"
    );
    f.send(2, PointerPhase::Ended, {40, 50}, 2.1);
    require(
        up == 1 && cancel == 0 && !control->isTracking() && !control->isHighlighted(),
        "A control disabled mid-track did not finish its tracking"
    );
    // A disabled control does not begin tracking.
    f.send(3, PointerPhase::Began, {40, 50}, 3);
    f.send(3, PointerPhase::Ended, {40, 50}, 3.1);
    require(down == 2 && up == 1, "A disabled control began tracking");
    control->setEnabled(true);
    f.send(4, PointerPhase::Began, {40, 50}, 4);
    f.send(4, PointerPhase::Ended, {40, 50}, 4.1);
    require(down == 3 && up == 2, "Inside release did not activate control");
}

// Records each _sendActionsForEvents:withEvent: pass with the highlight it saw.
struct PassControl : Control {
    std::vector<std::pair<ControlEvent, bool>> passes_;
    ControlEvent triggered_ = ControlEvent::None;

    ControlEvent controlEventsForActionTriggered() const override {
        return triggered_;
    }

    protected:
    void sendActionsForEvents(ControlEvent events, const Event *event) override {
        passes_.push_back({events, isHighlighted()});
        Control::sendActionsForEvents(events, event);
    }
};

// Enter and Exit go in their own pass before DragInside or DragOutside, the up event is sent while the
// control is still highlighted, and PrimaryActionTriggered follows the target-actions of
// controlEventsForActionTriggered as a second pass.
void controlEventPasses() {
    Fixture f;
    auto control = std::make_shared<PassControl>();
    control->triggered_ = ControlEvent::TouchUpInside;
    control->setFrame({0, 0, 100, 100});
    f.window->addSubview(control);
    std::vector<std::string> order;
    control->setAction([&](auto) { order.push_back("primary"); });
    control->addAction([&](auto) { order.push_back("upInside"); }, ControlEvent::TouchUpInside);
    control->addAction([&](auto) { order.push_back("upInside2"); }, ControlEvent::TouchUpInside);
    f.send(1, PointerPhase::Began, {40, 50}, 1);
    f.send(1, PointerPhase::Moved, {300, 300}, 1.1);
    f.send(1, PointerPhase::Moved, {40, 50}, 1.2);
    f.send(1, PointerPhase::Ended, {40, 50}, 1.3);
    using P = std::pair<ControlEvent, bool>;
    require(
        control->passes_ ==
            std::vector<P>{
                {ControlEvent::TouchDown, true},
                {ControlEvent::TouchDragExit, false},
                {ControlEvent::TouchDragOutside, false},
                {ControlEvent::TouchDragEnter, true},
                {ControlEvent::TouchDragInside, true},
                {ControlEvent::TouchUpInside, true},
                {ControlEvent::PrimaryActionTriggered, true},
            },
        "Control event passes or the highlight around the up event differ from UIKit"
    );
    require(
        order == std::vector<std::string>{"upInside", "upInside2", "primary"},
        "PrimaryActionTriggered did not follow the TouchUpInside target-actions"
    );
    require(
        !control->isHighlighted() && !control->isTracking(), "The control stayed highlighted after the lift"
    );
    // A plain control sends no PrimaryActionTriggered.
    control->passes_.clear();
    control->triggered_ = ControlEvent::None;
    f.send(2, PointerPhase::Began, {40, 50}, 2);
    f.send(2, PointerPhase::Ended, {40, 50}, 2.1);
    require(
        control->passes_.size() == 2 && control->passes_.back().first == ControlEvent::TouchUpInside,
        "A plain control sent PrimaryActionTriggered"
    );
}

void controlDelayedUnhighlight() {
    Fixture f;
    auto control = std::make_shared<PassControl>();
    control->setFrame({0, 0, 100, 100});
    f.window->addSubview(control);
    const auto dispatcher = f.window->eventDispatcher();
    // A touch that moved out and lifts back inside in its end frame finds the control unhighlighted.
    f.send(1, PointerPhase::Began, {40, 50}, 1);
    f.send(1, PointerPhase::Moved, {300, 300}, 1.05);
    require(!control->isHighlighted(), "The touch outside left the control highlighted");
    f.send(1, PointerPhase::Ended, {40, 50}, 1.1);
    using P = std::pair<ControlEvent, bool>;
    require(
        std::vector<P>(control->passes_.end() - 2, control->passes_.end()) ==
            std::vector<P>{{ControlEvent::TouchDragEnter, true}, {ControlEvent::TouchUpInside, true}},
        "The lift did not highlight before its Enter and up events"
    );
    require(
        control->isHighlighted() && dispatcher->hasPendingTimers(), "No delayed unhighlight was scheduled"
    );
    f.scene->update(1.2);
    require(control->isHighlighted(), "The delayed unhighlight came early");
    f.scene->update(1.23);
    require(
        !control->isHighlighted() && !dispatcher->hasPendingTimers(), "The delayed unhighlight did not come"
    );
    // A setHighlighted call cancels the pending unhighlight.
    f.send(2, PointerPhase::Began, {40, 50}, 2);
    control->setHighlighted(false);
    f.send(2, PointerPhase::Ended, {40, 50}, 2.1);
    control->setHighlighted(true);
    require(!dispatcher->hasPendingTimers(), "setHighlighted did not cancel the delayed unhighlight");
    f.scene->update(3);
    require(control->isHighlighted(), "A cancelled unhighlight still ran");
    control->setHighlighted(false);
    // A lift outside unhighlights at once.
    f.send(3, PointerPhase::Began, {40, 50}, 4);
    control->setHighlighted(false);
    f.send(3, PointerPhase::Ended, {300, 300}, 4.1);
    require(!control->isHighlighted() && !dispatcher->hasPendingTimers(), "A lift outside highlighted");
    // A control destroyed with its unhighlight pending: the timer leaves without running.
    f.send(4, PointerPhase::Began, {40, 50}, 5);
    control->setHighlighted(false);
    f.send(4, PointerPhase::Ended, {40, 50}, 5.1);
    require(dispatcher->hasPendingTimers(), "The delayed unhighlight was not pending");
    std::weak_ptr<PassControl> weak = control;
    control->removeFromSuperview();
    control.reset();
    require(weak.expired(), "The pending unhighlight kept the control alive");
    require(!dispatcher->hasPendingTimers(), "The destroyed control's unhighlight stayed scheduled");
    f.scene->update(6);
}

void controlTouchDownRepeat() {
    Fixture f;
    auto control = std::make_shared<Control>();
    control->setFrame({0, 0, 200, 200});
    f.window->addSubview(control);
    std::vector<unsigned> repeats;
    int downs = 0;
    control->addAction([&](auto) { ++downs; }, ControlEvent::TouchDown);
    control->addAction(
        [&](auto) { repeats.push_back(static_cast<unsigned>(downs)); }, ControlEvent::TouchDownRepeat
    );
    const auto tap = [&](uint64_t id, ipr::Point point, double time) {
        f.send(id, PointerPhase::Began, point, time);
        f.send(id, PointerPhase::Ended, point, time + 0.05);
    };
    tap(1, {40, 50}, 1);
    tap(2, {60, 70}, 1.3);
    tap(3, {80, 90}, 1.6);
    require(
        downs == 3 && repeats == std::vector<unsigned>{2, 3}, "Taps in a row did not repeat the touch down"
    );
    // A tap later than 0.35 s after the previous lift starts a new series.
    tap(4, {40, 50}, 2.2);
    require(downs == 4 && repeats.size() == 2, "A late tap repeated the touch down");
    // A tap 45 points or more from where the series started starts a new one.
    tap(5, {40, 100}, 2.4);
    require(downs == 5 && repeats.size() == 2, "A distant tap repeated the touch down");
    tap(6, {40, 110}, 2.6);
    require(repeats == std::vector<unsigned>{2, 3, 6}, "The new series did not repeat");
    // A touch held longer than 0.75 s ends the series, and its tap count becomes 0 when it lifts.
    f.send(7, PointerPhase::Began, {40, 50}, 4);
    f.send(7, PointerPhase::Moved, {40, 50}, 4.8);
    f.send(7, PointerPhase::Ended, {40, 50}, 4.9);
    tap(8, {40, 50}, 5);
    require(downs == 8 && repeats.size() == 3, "A long press continued the tap series");
}

// Records the touches it receives and never changes state.
struct TouchRecordingRecognizer : GestureRecognizer {
    int touches = 0;

    TouchRecordingRecognizer() {
        setCancelsTouchesInView(false);
        setDelaysTouchesEnded(false);
    }

    protected:
    void touchesBegan(const Touches &began, const Event &) override {
        touches += static_cast<int>(began.size());
    }
};

void disabledControlIsNotHit() {
    Fixture f;
    auto beneath = std::make_shared<Recorder>();
    beneath->setFrame({200, 200, 100, 100});
    f.window->addSubview(beneath);
    auto control = std::make_shared<Control>();
    control->setFrame({200, 200, 100, 100});
    f.window->addSubview(control);
    auto child = std::make_shared<View>();
    child->setFrame({10, 10, 50, 50});
    control->addSubview(child);
    auto onControl = std::make_shared<TouchRecordingRecognizer>();
    auto onChild = std::make_shared<TouchRecordingRecognizer>();
    control->addGestureRecognizer(onControl);
    child->addGestureRecognizer(onChild);
    auto tap = std::make_shared<TapGestureRecognizer>();
    int taps = 0;
    const auto tapTarget = uiui::testing::addAction(tap, [&](auto) { ++taps; });
    f.window->addGestureRecognizer(tap);
    int downs = 0;
    control->addAction([&](auto) { ++downs; }, ControlEvent::TouchDown);
    require(f.window->hitTest({220, 220}) == child, "An enabled control's subview was not hit");
    control->setEnabled(false);
    require(f.window->hitTest({220, 220}) == beneath, "A disabled control or its subview was hit");
    f.send(1, PointerPhase::Began, {220, 220}, 1);
    f.send(1, PointerPhase::Ended, {220, 220}, 1.05);
    f.scene->update(1.5);
    require(
        downs == 0 && onControl->touches == 0 && onChild->touches == 0, "The disabled control got the touch"
    );
    require(
        !beneath->phases_.empty() && beneath->phases_.front() == TouchPhase::Began, "The sibling missed it"
    );
    require(taps == 1, "The ancestor's tap did not recognize behind the disabled control");
    // A disabled exclusive-touch control cannot claim the window.
    control->setExclusiveTouch(true);
    f.send(2, PointerPhase::Began, {220, 220}, 2);
    require(!f.window->exclusiveTouchView(), "A disabled exclusive-touch control claimed the window");
    f.send(2, PointerPhase::Ended, {220, 220}, 2.05);
    control->setEnabled(true);
    f.send(3, PointerPhase::Began, {280, 280}, 3);
    require(f.window->exclusiveTouchView() == control && downs == 1, "The enabled control did not track");
    f.send(3, PointerPhase::Ended, {280, 280}, 3.05);
}

// A pending delayed unhighlight outlives its window's dispatcher, as UIKit's delayed perform outlives any
// window: the control unhighlights when the dispatcher goes away.
void controlUnhighlightOutlivesDispatcher() {
    auto root = std::make_shared<View>();
    root->setFrame({0, 0, 200, 200});
    auto control = std::make_shared<Control>();
    control->setFrame({0, 0, 100, 100});
    root->addSubview(control);
    auto dispatcher = EventDispatcher::create(root);
    uiui::testing::sendTouch(dispatcher, {1, PointerPhase::Began, {40, 50}, 1});
    uiui::testing::sendTouch(dispatcher, {1, PointerPhase::Moved, {300, 300}, 1.05});
    uiui::testing::sendTouch(dispatcher, {1, PointerPhase::Ended, {40, 50}, 1.1});
    require(control->isHighlighted() && dispatcher->hasPendingTimers(), "No delayed unhighlight was pending");
    root.reset();
    dispatcher.reset();
    require(!control->isHighlighted(), "The control stayed highlighted after its dispatcher went away");
}

// A gesture recognizer that delays the touches it receives and fails a fixed time after its touch began.
struct DelayingRecognizer : GestureRecognizer {
    std::optional<double> began;

    DelayingRecognizer() {
        setDelaysTouchesBegan(true);
        setCancelsTouchesInView(false);
    }

    protected:
    void touchesBegan(const Touches &, const Event &event) override {
        if (!began) {
            began = event.timestamp();
        }
    }

    void advanceTime(double timestamp) override {
        if (began && timestamp >= *began + 0.1) {
            setState(GestureState::Failed);
        }
    }

    void reset() override {
        began.reset();
        GestureRecognizer::reset();
    }
};

// A control that should not track passes its touches up the responder chain: here a control disabled while
// its touch's touchesBegan was delayed.
void disabledControlPassesTouchesUp() {
    Fixture f;
    auto control = std::make_shared<Control>();
    control->setFrame({10, 10, 50, 50});
    f.view->addSubview(control);
    auto delaying = std::make_shared<DelayingRecognizer>();
    f.window->addGestureRecognizer(delaying);
    int downs = 0;
    control->addAction([&](auto) { ++downs; }, ControlEvent::TouchDown);
    f.send(1, PointerPhase::Began, {40, 50}, 1);
    require(f.view->phases_.empty(), "The touch was not delayed");
    control->setEnabled(false);
    f.scene->update(1.2);
    require(downs == 0 && !control->isTracking(), "The disabled control tracked the delayed touch");
    require(
        f.view->phases_.size() == 1 && f.view->phases_.front() == TouchPhase::Began,
        "The disabled control did not pass the touch to its superview"
    );
    f.send(1, PointerPhase::Ended, {40, 50}, 1.3);
}

struct Relations : GestureRecognizerDelegate {
    GestureRecognizer *preferred_ = nullptr;
    int queries_ = 0;
    bool inverse_ = false;
    bool cycle_ = false;

    bool shouldRecognizeSimultaneously(const GestureRecognizer &, const GestureRecognizer &) override {
        return true;
    }

    bool shouldRequireFailureOf(const GestureRecognizer &, const GestureRecognizer &other) override {
        ++queries_;
        return cycle_ || (!inverse_ && &other == preferred_);
    }

    bool shouldBeRequiredToFailBy(const GestureRecognizer &recognizer, const GestureRecognizer &) override {
        return inverse_ && &recognizer == preferred_;
    }
};

void dynamicDependencies() {
    for (bool inverse : {false, true}) {
        Fixture f;
        auto a = std::make_shared<TapGestureRecognizer>();
        auto b = std::make_shared<TapGestureRecognizer>();
        auto delegate = std::make_shared<Relations>();
        delegate->preferred_ = b.get();
        delegate->inverse_ = inverse;
        a->setDelegate(delegate);
        b->setDelegate(delegate);
        int first = 0, second = 0;
        const auto aTarget = uiui::testing::addAction(a, [&](auto) { ++first; });
        const auto bTarget = uiui::testing::addAction(b, [&](auto) { ++second; });
        f.view->addGestureRecognizer(a);
        f.view->addGestureRecognizer(b);
        f.send(1, PointerPhase::Began);
        const auto queries = delegate->queries_;
        f.send(1, PointerPhase::Moved, {41, 50}, 1.05);
        require(delegate->queries_ == queries, "Dynamic relations queried every input sample");
        f.send(1, PointerPhase::Ended, {41, 50}, 1.1);
        require(
            first == 0 && second == 1, "Dynamic dependency direction or simultaneous precedence incorrect"
        );
        delegate->cycle_ = true;
        delegate->inverse_ = false;
        f.send(2, PointerPhase::Began, {40, 50}, 2);
        f.send(2, PointerPhase::Ended, {40, 50}, 2.1);
        require(
            first + second == 2 && !f.window->eventDispatcher()->hasPendingGestures(),
            "Dynamic cycle did not settle on exactly one recognition"
        );
    }
}
} // namespace

// A window is a window from its creation, so views added to it before its scene or its dispatcher exist
// move into it then, and a control makes the pointer interaction its initializer enabled.
void viewsJoinAWindowBeforeItsDispatcher() {
    struct MoveRecorder final : View {
        std::vector<std::pair<bool, bool>> moves;

        void didMoveFromWindow(
            const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
        ) override {
            View::didMoveFromWindow(fromWindow, toWindow);
            moves.emplace_back(fromWindow != nullptr, toWindow != nullptr);
        }
    };

    auto window = std::make_shared<Window>();
    window->setFrame({0, 0, 200, 200});
    auto container = std::make_shared<View>();
    auto recorder = std::make_shared<MoveRecorder>();
    container->addSubview(recorder);
    auto control = std::make_shared<SegmentedControl>();
    control->setSegments({{"One"}, {"Two"}});
    container->addSubview(control);
    window->addSubview(container);
    require(
        recorder->moves.size() == 1 && !recorder->moves[0].first && recorder->moves[0].second,
        "A view added to a window without a dispatcher did not move into it"
    );
    require(!control->gestureRecognizers().empty(), "The control's pointer interaction was not made");
    auto scene = std::make_shared<WindowScene>();
    scene->setBounds({0, 0, 200, 200});
    scene->addWindow(window);
    window->makeKeyAndVisible();
    require(recorder->moves.size() == 1, "Joining a scene moved the window's views again");
    container->removeFromSuperview();
    require(
        recorder->moves.size() == 2 && recorder->moves[1].first && !recorder->moves[1].second,
        "A view removed from the window did not leave it"
    );
}

int main() {
    try {
        responderAndTouch();
        capturedForwardingAndCustomGesture();
        firstResponderAndActions();
        windowsAndLifetime();
        viewsJoinAWindowBeforeItsDispatcher();
        multipleTouchesAndReentrancy();
        controlTracking();
        controlEventPasses();
        controlDelayedUnhighlight();
        controlTouchDownRepeat();
        disabledControlIsNotHit();
        controlUnhighlightOutlivesDispatcher();
        disabledControlPassesTouchesUp();
        dynamicDependencies();
        std::cout << "Responder and window tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
