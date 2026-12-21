//
//  Created by ktiays on 2026/11/9.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// Timers on the owning thread, fired from an event dispatcher's input and update path.

#include "UiUi/Application/Application.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Gestures/HoverGestureRecognizer/HoverGestureRecognizer.h"
#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "UiUi/Testing/TouchDigitizer.h"
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool value, const char *message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

std::shared_ptr<uiui::EventDispatcher> makeDispatcher(std::shared_ptr<uiui::View> &root) {
    root = std::make_shared<uiui::View>();
    root->setFrame({0, 0, 200, 200});
    return uiui::EventDispatcher::create(root);
}

// A one-shot timer fires at the first update that reaches its fire date, once, and is then invalid.
void oneShotFiresOnce() {
    std::shared_ptr<uiui::View> root;
    const auto dispatcher = makeDispatcher(root);
    dispatcher->update(1);
    std::vector<double> fired;
    const auto timer =
        uiui::Timer::create(0.12, false, [&](uiui::Timer &) { fired.push_back(dispatcher->currentTime()); });
    dispatcher->addTimer(timer);
    require(
        timer->fireDate() == 1.12 && dispatcher->hasPendingTimers(), "The timer was not scheduled at 1.12"
    );
    dispatcher->update(1.1);
    require(fired.empty(), "The timer fired before its fire date");
    dispatcher->update(1.2);
    require(fired == std::vector<double>{1.2}, "The timer did not fire at the update that reached it");
    require(
        !timer->isValid() && !timer->fireDate() && !dispatcher->hasPendingTimers(), "A fired timer stayed"
    );
    dispatcher->update(2);
    require(fired.size() == 1, "A one-shot timer fired twice");
    bool threw = false;
    try {
        dispatcher->addTimer(timer);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    require(threw, "An invalidated timer was scheduled again");
}

// A repeating timer fires once per update even after several intervals, then moves past the current time.
void repeatingTimerSkipsMissedFires() {
    std::shared_ptr<uiui::View> root;
    const auto dispatcher = makeDispatcher(root);
    int count = 0;
    const auto timer = uiui::Timer::create(0.1, true, [&](uiui::Timer &self) {
        ++count;
        if (count == 3) {
            self.invalidate();
        }
    });
    dispatcher->addTimer(timer);
    dispatcher->update(0.35);
    require(count == 1, "A late update fired a repeating timer more than once");
    require(
        timer->fireDate() && *timer->fireDate() > 0.35 && *timer->fireDate() < 0.45,
        "The next fire date was not"
    );
    dispatcher->update(0.41);
    dispatcher->update(0.6);
    require(
        count == 3 && !timer->isValid() && !dispatcher->hasPendingTimers(),
        "Invalidation from the block failed"
    );
    dispatcher->update(1);
    require(count == 3, "An invalidated timer fired");
}

// Timers fire in fire-date order before the input frame that reaches them is delivered; a timer a block
// schedules fires at a later input or update.
void timersFireBeforeInputInOrder() {
    std::shared_ptr<uiui::View> root;
    const auto dispatcher = makeDispatcher(root);
    std::vector<std::string> order;

    struct Recorder : uiui::View {
        std::vector<std::string> *order = nullptr;

        void touchesBegan(const uiui::Touches &, const uiui::Event &) override {
            order->push_back("touch");
        }
    };

    auto view = std::make_shared<Recorder>();
    view->order = &order;
    view->setFrame({0, 0, 200, 200});
    root->addSubview(view);
    const auto late = uiui::Timer::create(0.2, false, [&](uiui::Timer &) { order.push_back("late"); });
    const auto early = uiui::Timer::create(0.1, false, [&](uiui::Timer &) {
        order.push_back("early");
        dispatcher->addTimer(uiui::Timer::create(0, false, [&](uiui::Timer &) {
            order.push_back("nested");
        }));
    });
    dispatcher->addTimer(late);
    dispatcher->addTimer(early);
    uiui::TouchContact contact;
    contact.identifier = 1;
    contact.phase = uiui::PointerPhase::Began;
    contact.location = {50, 50};
    dispatcher->dispatchTouches({0.3, {contact}});
    require(
        order == std::vector<std::string>{"early", "late", "touch"},
        "Timers did not fire in order before the input that reached them"
    );
    dispatcher->update(0.31);
    require(order.back() == "nested", "A timer scheduled by a block did not fire later");
}

// The dispatcher retains a scheduled timer; the timer's block owns what it captures, so an owner the block
// captures weakly is destroyed with the timer pending and the block then does nothing.
void ownerDestroyedWithPendingTimer() {
    std::shared_ptr<uiui::View> root;
    const auto dispatcher = makeDispatcher(root);

    struct Owner {
        int fired = 0;
    };

    auto owner = std::make_shared<Owner>();
    const std::weak_ptr<Owner> weakOwner = owner;
    int blocksRun = 0;
    std::weak_ptr<uiui::Timer> weakTimer;
    {
        const auto timer = uiui::Timer::create(0.5, false, [weakOwner, &blocksRun](uiui::Timer &) {
            ++blocksRun;
            if (const auto strong = weakOwner.lock()) {
                ++strong->fired;
            }
        });
        weakTimer = timer;
        dispatcher->addTimer(timer);
    }
    require(!weakTimer.expired(), "The dispatcher did not retain its scheduled timer");
    owner.reset();
    require(weakOwner.expired(), "The timer kept its owner alive");
    dispatcher->update(1);
    require(blocksRun == 1 && weakTimer.expired(), "The timer did not fire and leave the dispatcher");
    // A dispatcher destroyed with a pending timer releases it without running its block.
    std::shared_ptr<uiui::View> otherRoot;
    auto other = makeDispatcher(otherRoot);
    bool ran = false;
    auto orphan = uiui::Timer::create(0.1, false, [&](uiui::Timer &) { ran = true; });
    other->addTimer(orphan);
    other.reset();
    otherRoot.reset();
    require(
        !ran && orphan->isValid() && !orphan->fireDate() && orphan.use_count() == 1,
        "The destroyed dispatcher kept or fired its timer"
    );
    // A timer that fires on teardown runs its block when its dispatcher goes away first.
    std::shared_ptr<uiui::View> lastRoot;
    auto last = makeDispatcher(lastRoot);
    bool teardownRan = false;
    auto lasting = uiui::Timer::create(10, false, [&](uiui::Timer &self) { teardownRan = !self.isValid(); });
    lasting->setFiresOnTeardown(true);
    last->addTimer(lasting);
    last.reset();
    lastRoot.reset();
    require(teardownRan && !lasting->isValid(), "A timer that fires on teardown did not run its block");
}

// Scheduling requests the host's next update; a scene with a pending timer keeps its updates coming.
void schedulingWakesTheHost() {
    auto application = std::make_shared<uiui::Application>();
    auto scene = std::make_shared<uiui::WindowScene>();
    scene->setBounds({0, 0, 200, 200});
    application->addScene(scene);
    auto window = std::make_shared<uiui::Window>();
    window->setFrame({0, 0, 200, 200});
    scene->addWindow(window);
    window->makeKeyAndVisible();
    scene->update(1);
    require(!scene->hasPendingUpdates(), "An idle scene reported pending updates");
    int redraws = 0;
    int owner = 0;
    window->layer()->addChangeObserver(&owner, [&](ipr::LayerChange) { ++redraws; });
    bool fired = false;
    const auto timer = uiui::Timer::create(0.25, false, [&](uiui::Timer &) { fired = true; });
    window->eventDispatcher()->addTimer(timer);
    require(redraws > 0, "Scheduling a timer did not request the host's next update");
    require(scene->hasPendingUpdates(), "A pending timer did not keep the scene's updates coming");
    scene->update(1.1);
    require(!fired && scene->hasPendingUpdates(), "The timer fired early or stopped the updates");
    scene->update(1.3);
    require(fired && !scene->hasPendingUpdates(), "The scene's update did not fire the timer");
    window->layer()->removeChangeObserver(&owner);
}

// An attached recognizer keeps the scene's updates coming only while its state advances with time: a hover
// resting on a view lets the host pause, a long press waiting for its duration does not
// (GestureRecognizer::advancesWithTime).
void gesturesKeepUpdatesOnlyWhileAdvancingWithTime() {
    auto application = std::make_shared<uiui::Application>();
    auto scene = std::make_shared<uiui::WindowScene>();
    scene->setBounds({0, 0, 200, 200});
    application->addScene(scene);
    auto window = std::make_shared<uiui::Window>();
    window->setFrame({0, 0, 200, 200});
    scene->addWindow(window);
    window->makeKeyAndVisible();
    auto view = std::make_shared<uiui::View>();
    view->setFrame({0, 0, 200, 200});
    window->addSubview(view);
    auto hover = std::make_shared<uiui::HoverGestureRecognizer>();
    view->addGestureRecognizer(hover);
    auto longPress = std::make_shared<uiui::LongPressGestureRecognizer>();
    view->addGestureRecognizer(longPress);
    scene->update(1);
    const auto dispatcher = window->eventDispatcher();
    dispatcher->dispatchHover({{50, 50}, false, 0, 1.01});
    dispatcher->dispatchHover({{60, 50}, false, 0, 1.02});
    scene->update(1.03);
    require(
        hover->state() == uiui::GestureState::Changed && dispatcher->hasPendingGestures(),
        "The hover recognizer was not attached and changing"
    );
    require(!scene->hasPendingUpdates(), "A hover resting on a view kept the scene's updates coming");
    uiui::testing::TouchDigitizer digitizer;
    dispatcher->dispatchTouches(digitizer.frame({1, uiui::PointerPhase::Began, {50, 50}, 1.1}));
    require(
        scene->hasPendingUpdates(), "A long press waiting for its duration did not keep the updates coming"
    );
    scene->update(1.2);
    scene->update(1.7);
    require(longPress->state() == uiui::GestureState::Began, "The long press did not begin with time");
    dispatcher->dispatchTouches(digitizer.frame({1, uiui::PointerPhase::Ended, {50, 50}, 1.8}));
    scene->update(1.85);
    require(!scene->hasPendingUpdates(), "The ended long press kept the scene's updates coming");
}

} // namespace

int main() {
    try {
        oneShotFiresOnce();
        repeatingTimerSkipsMissedFires();
        timersFireBeforeInputInOrder();
        ownerDestroyedWithPendingTimer();
        schedulingWakesTheHost();
        gesturesKeepUpdatesOnlyWhileAdvancingWithTime();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "Timer tests passed\n";
    return 0;
}
