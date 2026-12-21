//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "UiUi/Views/Control/Control.h"
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include "Tests/Support/GestureActions.h"
#include "Tests/Support/TouchInput.h"

using namespace uiui;

namespace {
void require(bool value, const std::string &message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

struct Fixture {
    std::shared_ptr<View> root = std::make_shared<View>();
    std::shared_ptr<View> target = std::make_shared<View>();
    std::shared_ptr<EventDispatcher> dispatcher;
    double time = 1;
    uint64_t pointer = 1;

    Fixture() {
        root->setFrame({0, 0, 400, 400});
        target->setFrame({0, 0, 400, 400});
        root->addSubview(target);
        dispatcher = EventDispatcher::create(root);
    }

    void send(
        PointerPhase phase,
        ipr::Point point,
        PointerKind kind,
        EventButtonMask buttons,
        KeyModifierFlags modifiers = KeyModifierFlags::None,
        double advance = 0.01
    ) {
        time += advance;
        PointerEvent sample;
        sample.identifier = pointer;
        sample.phase = phase;
        sample.location = point;
        sample.timestamp = time;
        sample.kind = kind;
        sample.buttons = static_cast<uint32_t>(buttons);
        sample.modifiers = static_cast<uint32_t>(modifiers);
        uiui::testing::sendTouch(dispatcher, sample);
        dispatcher->update(time);
    }

    // A press and its release with `buttons` held (released with none), as a host reports a click.
    void click(EventButtonMask buttons, KeyModifierFlags modifiers = KeyModifierFlags::None) {
        ++pointer;
        send(PointerPhase::Began, {100, 100}, PointerKind::IndirectPointer, buttons, modifiers);
        send(PointerPhase::Ended, {100, 100}, PointerKind::IndirectPointer, EventButtonMask::None, modifiers);
    }

    void tap() {
        ++pointer;
        send(PointerPhase::Began, {100, 100}, PointerKind::Touch, EventButtonMask::None);
        send(PointerPhase::Ended, {100, 100}, PointerKind::Touch, EventButtonMask::None);
    }

    void settle() {
        time += 1;
        dispatcher->update(time);
    }
};

struct Recognized {
    int count = 0;
    std::shared_ptr<testing::ActionTarget> target;

    explicit Recognized(const std::shared_ptr<GestureRecognizer> &recognizer) {
        target = testing::addAction(recognizer, [this](auto sender) {
            if (sender->state() == GestureState::Ended || sender->state() == GestureState::Began) {
                ++count;
            }
        });
    }
};

// A tap requires the primary button; a secondary click does not recognize it, and neither does a Control-
// click.
void tapRequiresPrimaryButtonByDefault() {
    Fixture f;
    auto tap = std::make_shared<TapGestureRecognizer>();
    f.target->addGestureRecognizer(tap);
    Recognized taps(tap);
    require(
        tap->buttonMaskRequired() == EventButtonMask::Primary, "A tap does not require the primary button"
    );
    f.click(EventButtonMask::Primary);
    require(taps.count == 1, "A primary click did not recognize the tap");
    f.settle();
    f.click(EventButtonMask::Secondary);
    require(taps.count == 1, "A secondary click recognized a primary tap");
    f.settle();
    f.click(EventButtonMask::Primary, KeyModifierFlags::Control);
    require(taps.count == 1, "A Control-click recognized a primary tap");
    f.settle();
    f.tap();
    require(taps.count == 2, "A touch did not recognize the tap");
}

// A tap that requires the secondary button recognizes a secondary click and a Control-click, not a primary
// click; touches are not pointer touches and are not tested.
void tapRequiringSecondaryButton() {
    Fixture f;
    auto tap = std::make_shared<TapGestureRecognizer>();
    tap->setButtonMaskRequired(EventButtonMask::Secondary);
    f.target->addGestureRecognizer(tap);
    Recognized taps(tap);
    f.click(EventButtonMask::Primary);
    require(taps.count == 0, "A primary click recognized a secondary tap");
    f.settle();
    f.click(EventButtonMask::Secondary);
    require(taps.count == 1, "A secondary click did not recognize a secondary tap");
    f.settle();
    f.click(EventButtonMask::Primary, KeyModifierFlags::Control);
    require(taps.count == 2, "A Control-click did not count as a secondary click");
    f.settle();
    f.tap();
    require(taps.count == 3, "A touch was held to the button mask");
    bool threw = false;
    try {
        tap->setButtonMaskRequired(EventButtonMask::None);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    require(threw, "An empty required button mask was accepted");
}

void longPressRequiringSecondaryButton() {
    Fixture f;
    auto press = std::make_shared<LongPressGestureRecognizer>(0.5);
    press->setButtonMaskRequired(EventButtonMask::Secondary);
    f.target->addGestureRecognizer(press);
    Recognized presses(press);
    ++f.pointer;
    f.send(PointerPhase::Began, {100, 100}, PointerKind::IndirectPointer, EventButtonMask::Primary);
    f.send(PointerPhase::Moved, {100, 100}, PointerKind::IndirectPointer, EventButtonMask::Primary, {}, 0.6);
    require(presses.count == 0, "A primary press recognized a secondary long press");
    f.send(PointerPhase::Ended, {100, 100}, PointerKind::IndirectPointer, EventButtonMask::None);
    f.settle();
    ++f.pointer;
    f.send(PointerPhase::Began, {100, 100}, PointerKind::IndirectPointer, EventButtonMask::Secondary);
    f.send(
        PointerPhase::Moved, {100, 100}, PointerKind::IndirectPointer, EventButtonMask::Secondary, {}, 0.6
    );
    require(presses.count == 1, "A held secondary press did not recognize the long press");
    f.send(PointerPhase::Ended, {100, 100}, PointerKind::IndirectPointer, EventButtonMask::None);
}

// Set for the touch of an indirect pointer.
void pointerTouches() {
    Fixture f;
    std::vector<bool> pointerTouches;

    struct Probe final : GestureRecognizer {
        std::vector<bool> *log = nullptr;

        void touchesBegan(const Touches &touches, const Event &) override {
            for (const auto &touch : touches) {
                log->push_back(touch->isPointerTouch());
            }
        }

        // Fails when its touch lifts, so that it resets before the next touch.
        void touchesEnded(const Touches &, const Event &) override {
            setState(GestureState::Failed);
        }
    };

    auto probe = std::make_shared<Probe>();
    probe->log = &pointerTouches;
    f.target->addGestureRecognizer(probe);
    f.click(EventButtonMask::Primary);
    f.settle();
    f.tap();
    require(pointerTouches == std::vector<bool>{true, false}, "The pointer touch flag is wrong");
}

void controlRequiredButtonMask() {
    Fixture f;
    auto control = std::make_shared<Control>();
    control->setFrame({0, 0, 400, 400});
    f.target->addSubview(control);
    int downs = 0;
    control->addAction([&](std::shared_ptr<Control>) { ++downs; }, ControlEvent::TouchDown);
    f.click(EventButtonMask::Secondary);
    require(downs == 0, "A secondary click tracked a control");
    f.settle();
    f.click(EventButtonMask::Primary);
    require(downs == 1, "A primary click did not track the control");
    f.settle();
    control->setRequiredButtonMask(EventButtonMask::Secondary);
    f.click(EventButtonMask::Secondary);
    require(downs == 2, "A control that requires the secondary button did not track a secondary click");
}

// The scene gives each window the frame's buttons and modifier keys.
void sceneKeepsTheEventsButtons() {
    auto scene = std::make_shared<WindowScene>();
    auto window = std::make_shared<Window>();
    scene->setBounds({0, 0, 400, 400});
    scene->addWindow(window);
    window->setFrame({0, 0, 400, 400});
    window->makeKeyAndVisible();
    scene->update(1);
    auto tap = std::make_shared<TapGestureRecognizer>();
    window->addGestureRecognizer(tap);
    std::vector<std::pair<EventButtonMask, KeyModifierFlags>> seen;
    auto target = testing::addAction(tap, [&](auto sender) {
        seen.push_back({sender->buttonMask(), sender->modifierFlags()});
    });
    PointerEvent sample{1, PointerPhase::Began, {100, 100}, 1.1, PointerKind::IndirectPointer};
    sample.buttons = static_cast<uint32_t>(EventButtonMask::Primary);
    sample.modifiers = static_cast<uint32_t>(KeyModifierFlags::Shift);
    uiui::testing::sendTouch(scene, sample);
    sample.phase = PointerPhase::Ended;
    sample.timestamp = 1.15;
    uiui::testing::sendTouch(scene, sample);
    require(
        seen.size() == 1 && seen.front().first == EventButtonMask::Primary &&
            seen.front().second == KeyModifierFlags::Shift,
        "The scene dropped the event's buttons or modifier keys"
    );
}
} // namespace

int main() {
    const std::vector<std::pair<const char *, void (*)()>> tests{
        {"tapRequiresPrimaryButtonByDefault", tapRequiresPrimaryButtonByDefault},
        {"tapRequiringSecondaryButton", tapRequiringSecondaryButton},
        {"longPressRequiringSecondaryButton", longPressRequiringSecondaryButton},
        {"pointerTouches", pointerTouches},
        {"controlRequiredButtonMask", controlRequiredButtonMask},
        {"sceneKeepsTheEventsButtons", sceneKeepsTheEventsButtons},
    };
    int failures = 0;
    for (const auto &[name, test] : tests) {
        try {
            test();
        } catch (const std::exception &error) {
            ++failures;
            std::cerr << "[FAIL] " << name << ": " << error.what() << '\n';
        }
    }
    if (failures) {
        return 1;
    }
    std::cout << "Pointer button tests passed\n";
    return 0;
}
