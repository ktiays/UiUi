//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// The window's scroll and transform events (UIScrollEvent, UITransformEvent) and the recognizers that read
// them: UIPanGestureRecognizer's scroll path, UIPinchGestureRecognizer and UIRotationGestureRecognizer.

#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Internal/ScrollEvent/ScrollEvent.h"
#include "UiUi/Events/Internal/TransformEvent/TransformEvent.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Gestures/PinchGestureRecognizer/PinchGestureRecognizer.h"
#include "UiUi/Gestures/RotationGestureRecognizer/RotationGestureRecognizer.h"
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>
#include "Tests/Support/GestureActions.h"
#include "Tests/Support/ScrollInput.h"

using namespace uiui;

namespace {
void require(bool value, const std::string &message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

void near(double actual, double expected, const std::string &message, double tolerance = 1e-9) {
    if (std::abs(actual - expected) > tolerance) {
        throw std::runtime_error(message + ": " + std::to_string(actual) + " != " + std::to_string(expected));
    }
}

// A root (400 × 400) holding `left` (0, 0, 200, 400) and `right` (200, 0, 200, 400).
struct Fixture {
    std::shared_ptr<View> root = std::make_shared<View>();
    std::shared_ptr<View> left = std::make_shared<View>();
    std::shared_ptr<View> right = std::make_shared<View>();
    std::shared_ptr<EventDispatcher> dispatcher;

    Fixture() {
        root->setFrame({0, 0, 400, 400});
        left->setFrame({0, 0, 200, 400});
        right->setFrame({200, 0, 200, 400});
        root->addSubview(left);
        root->addSubview(right);
        dispatcher = EventDispatcher::create(root);
    }
};

struct Recorder {
    std::vector<GestureState> states;
    std::shared_ptr<testing::ActionTarget> target;

    explicit Recorder(const std::shared_ptr<GestureRecognizer> &recognizer) {
        target = testing::addAction(recognizer, [this](auto sender) { states.push_back(sender->state()); });
    }
};

void scrollEventPhasesAndTypes() {
    detail::ScrollEvent event(1);
    const auto root = std::make_shared<View>();
    const auto phaseFor = [&](InputPhase phase) {
        auto frame = testing::trackpadScroll({}, {}, 1, phase);
        event.setHIDEvent(frame, root, 1);
        const auto result = event.phase();
        event.clearHIDEvent();
        return result;
    };
    require(phaseFor(InputPhase::MayBegin) == ScrollPhase::MayBegin, "MayBegin");
    require(phaseFor(InputPhase::Began) == ScrollPhase::Began, "Began");
    require(phaseFor(InputPhase::Changed) == ScrollPhase::Changed, "Changed");
    require(phaseFor(InputPhase::Ended) == ScrollPhase::Ended, "Ended");
    require(phaseFor(InputPhase::Cancelled) == ScrollPhase::Cancelled, "Cancelled");
    require(phaseFor(InputPhase::None) == ScrollPhase::None, "None");

    // A discrete Began right after a Changed stays Changed; a continuous one does not.
    event.setHIDEvent(testing::wheelScroll({}, {}, 1, InputPhase::Changed), root, 1);
    event.clearHIDEvent();
    event.setHIDEvent(testing::wheelScroll({}, {}, 1, InputPhase::Began), root, 1);
    require(event.phase() == ScrollPhase::Changed, "A discrete Began after Changed did not stay Changed");
    event.clearHIDEvent();
    event.setHIDEvent(testing::trackpadScroll({}, {}, 1, InputPhase::Changed), root, 1);
    event.clearHIDEvent();
    event.setHIDEvent(testing::trackpadScroll({}, {}, 1, InputPhase::Began), root, 1);
    require(event.phase() == ScrollPhase::Began, "A continuous Began after Changed did not begin");
    event.clearHIDEvent();

    // A repeated terminal phase is not sent.
    event.setHIDEvent(testing::trackpadScroll({}, {}, 1, InputPhase::Ended), root, 1);
    require(event.shouldSendEvent(), "The first end was not sent");
    event.clearHIDEvent();
    event.setHIDEvent(testing::trackpadScroll({}, {}, 1, InputPhase::Ended), root, 1);
    require(!event.shouldSendEvent(), "A repeated end was sent");
    event.clearHIDEvent();

    auto mouse = testing::trackpadScroll({}, {}, 1, InputPhase::Began);
    mouse.source = ScrollSource::Mouse;
    event.setHIDEvent(mouse, root, 1);
    require(
        event.scrollType() == ScrollType::Continuous &&
            event.scrollDeviceCategory() == ScrollDeviceCategory::ContinuousMouse,
        "A mouse with a touch surface was not a continuous mouse"
    );
    mouse.hasDigitizerSurface = false;
    mouse.highResolution = true;
    event.setHIDEvent(mouse, root, 1);
    require(
        event.scrollType() == ScrollType::Discrete &&
            event.scrollDeviceCategory() == ScrollDeviceCategory::HighResolutionDiscreteMouse,
        "A wheel was not discrete"
    );
    event.clearHIDEvent();
    require(event.scrollType() == ScrollType::Continuous, "An event without input was not continuous");
}

void adjustedDeltas() {
    detail::ScrollEvent event(1);
    const auto root = std::make_shared<View>();
    auto wheel = testing::wheelScroll({}, {1, -2}, 1, InputPhase::Changed);
    wheel.nonAcceleratedDelta = ipr::Point{0.5, 0};
    event.setHIDEvent(wheel, root, 1);
    auto delta = event.adjustedDeltaForPan(true, true);
    require(delta.x == 3 && delta.y == -3, "The discrete minimum was not applied");
    delta = event.adjustedDeltaForPan(false, true);
    require(delta.x == 3 && delta.y == 0, "The non-accelerated delta was not used");
    // Without honoring the preference the delta is negated unless the device inverts the direction.
    delta = event.adjustedDeltaForPan(true, false);
    require(delta.x == -3 && delta.y == 3, "The direction preference was not undone");
    wheel.directionInvertedFromDevice = true;
    event.setHIDEvent(wheel, root, 1);
    delta = event.adjustedDeltaForPan(true, false);
    require(delta.x == 3 && delta.y == -3, "An inverting device's delta was negated");
    // Shift on a low-resolution discrete scroll swaps and negates the axes.
    wheel.directionInvertedFromDevice = false;
    wheel.delta = {0, 10};
    wheel.modifiers = static_cast<uint32_t>(KeyModifierFlags::Shift);
    event.setHIDEvent(wheel, root, 1);
    delta = event.adjustedDeltaForPan(true, true);
    require(delta.x == -10 && delta.y == 0, "Shift did not swap a wheel's axes");
    wheel.highResolution = true;
    event.setHIDEvent(wheel, root, 1);
    delta = event.adjustedDeltaForPan(true, true);
    require(delta.x == 0 && delta.y == 10, "Shift swapped a high-resolution wheel's axes");
    // A continuous scroll keeps small deltas.
    auto trackpad = testing::trackpadScroll({}, {0.5, 1}, 1, InputPhase::Changed);
    trackpad.modifiers = static_cast<uint32_t>(KeyModifierFlags::Shift);
    event.setHIDEvent(trackpad, root, 1);
    delta = event.adjustedDeltaForPan(true, true);
    require(delta.x == 0.5 && delta.y == 1, "A continuous delta was adjusted");
}

// _gestureRecognizersForWindow: hit-tests at MayBegin or Began only and keeps the recognizers; the
// dispatch drops them after the end.
void hitTestingIsCached() {
    Fixture f;
    auto leftPan = std::make_shared<PanGestureRecognizer>();
    auto rightPan = std::make_shared<PanGestureRecognizer>();
    leftPan->setAllowedScrollTypesMask(ScrollTypeMask::All);
    rightPan->setAllowedScrollTypesMask(ScrollTypeMask::All);
    f.left->addGestureRecognizer(leftPan);
    f.right->addGestureRecognizer(rightPan);
    // A Changed without a beginning reaches nobody.
    f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 50}, 1, InputPhase::Changed));
    require(leftPan->state() == GestureState::Possible, "A scroll without a beginning was delivered");
    require(f.dispatcher->scrollEvent()->keptGestureRecognizers().empty(), "A Changed hit-tested");
    f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 1.1, InputPhase::MayBegin));
    require(
        f.dispatcher->scrollEvent()->keptGestureRecognizers().size() == 1,
        "MayBegin did not keep the left pan"
    );
    // The sequence stays with the recognizers of its beginning.
    f.dispatcher->dispatchScroll(testing::trackpadScroll({300, 100}, {}, 1.11, InputPhase::Began));
    f.dispatcher->dispatchScroll(testing::trackpadScroll({300, 100}, {0, 20}, 1.12, InputPhase::Changed));
    require(
        leftPan->state() == GestureState::Began && rightPan->state() == GestureState::Possible,
        "The sequence changed recognizers"
    );
    f.dispatcher->dispatchScroll(testing::trackpadScroll({300, 100}, {}, 1.13, InputPhase::Ended));
    require(f.dispatcher->scrollEvent()->keptGestureRecognizers().empty(), "The end kept the recognizers");
    require(f.dispatcher->scrollEvent()->phase() == ScrollPhase::None, "The dispatch kept the input");
    f.dispatcher->update(1.2);
    // A new sequence hit-tests again.
    f.dispatcher->dispatchScroll(testing::trackpadScroll({300, 100}, {}, 2, InputPhase::Began));
    f.dispatcher->dispatchScroll(testing::trackpadScroll({300, 100}, {0, 20}, 2.01, InputPhase::Changed));
    require(rightPan->state() == GestureState::Began, "A new sequence was not hit-tested");
    // Cancelling the window's input sends the cancelled phase to a sequence that has not ended.
    Recorder recorder(rightPan);
    f.dispatcher->cancelAllPointers();
    require(
        !recorder.states.empty() && recorder.states.back() == GestureState::Cancelled,
        "Cancelling the input did not cancel the scroll's recognizer"
    );
    require(f.dispatcher->scrollEvent()->keptGestureRecognizers().empty(), "Cancelling kept the recognizers");
}

void panScrollPath() {
    {
        Fixture f;
        auto pan = std::make_shared<PanGestureRecognizer>();
        f.left->addGestureRecognizer(pan);
        Recorder recorder(pan);
        // allowedScrollTypesMask: none by default, then only the allowed type.
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 1, InputPhase::Began));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 30}, 1.01, InputPhase::Changed));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 1.02, InputPhase::Ended));
        require(recorder.states.empty(), "A pan received scrolls by default");
        pan->setAllowedScrollTypesMask(ScrollTypeMask::Discrete);
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 1.1, InputPhase::Began));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 30}, 1.11, InputPhase::Changed));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 1.12, InputPhase::Ended));
        require(recorder.states.empty(), "A discrete pan received a continuous scroll");
    }
    {
        Fixture f;
        auto pan = std::make_shared<PanGestureRecognizer>();
        pan->setAllowedScrollTypesMask(ScrollTypeMask::Continuous);
        f.left->addGestureRecognizer(pan);
        Recorder recorder(pan);
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 1, InputPhase::Began));
        require(pan->state() == GestureState::Possible, "A continuous Began began the pan");
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 6}, 1.01, InputPhase::Changed));
        require(pan->state() == GestureState::Possible, "The pan began within its hysteresis");
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 6}, 1.02, InputPhase::Changed));
        require(
            recorder.states == std::vector{GestureState::Began}, "The pan did not begin past its hysteresis"
        );
        near(pan->translation().y, 2, "The hysteresis was not removed from the translation");
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 10}, 1.03, InputPhase::Changed));
        near(pan->translation().y, 12, "A change did not move the translation");
        near(pan->velocity().y, 1000 * .2 + 600 * .8, "The scroll's velocity samples were not blended");
        // The pan's location moves with the deltas from the event's location.
        near(pan->locationInView()->y, 122, "The pan's location did not follow the deltas");
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 1.04, InputPhase::Ended));
        require(recorder.states.back() == GestureState::Ended, "The scroll's end did not end the pan");
    }
    {
        // An end more than 0.13 s after the last change drops the velocity.
        Fixture f;
        auto pan = std::make_shared<PanGestureRecognizer>();
        pan->setAllowedScrollTypesMask(ScrollTypeMask::All);
        f.left->addGestureRecognizer(pan);
        ipr::Point velocity{1, 1};
        const auto target = testing::addAction(pan, [&](auto sender) {
            if (sender->state() == GestureState::Ended) {
                velocity = static_cast<PanGestureRecognizer &>(*sender).velocity();
            }
        });
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 1, InputPhase::Began));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 20}, 1.01, InputPhase::Changed));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 20}, 1.02, InputPhase::Changed));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 1.16, InputPhase::Ended));
        require(velocity.x == 0 && velocity.y == 0, "A late end kept the velocity");
        f.dispatcher->update(1.2);
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 2, InputPhase::Began));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 20}, 2.01, InputPhase::Changed));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {0, 20}, 2.02, InputPhase::Changed));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 2.1, InputPhase::Ended));
        require(velocity.y > 0, "A prompt end dropped the velocity");
    }
    {
        // A discrete scroll begins with its first event; an end without a beginning fails the pan.
        Fixture f;
        auto pan = std::make_shared<PanGestureRecognizer>();
        pan->setAllowedScrollTypesMask(ScrollTypeMask::All);
        f.left->addGestureRecognizer(pan);
        Recorder recorder(pan);
        f.dispatcher->dispatchScroll(testing::wheelScroll({100, 100}, {0, 1}, 1, InputPhase::Began));
        require(
            recorder.states == std::vector{GestureState::Began}, "A discrete scroll did not begin at once"
        );
        near(pan->translation().y, 3 - 0.001, "A discrete scroll's translation");
        f.dispatcher->dispatchScroll(testing::wheelScroll({100, 100}, {}, 1.1, InputPhase::Ended));
        require(recorder.states.back() == GestureState::Ended, "A discrete scroll did not end");
        f.dispatcher->update(1.2);
        recorder.states.clear();
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 2, InputPhase::MayBegin));
        f.dispatcher->dispatchScroll(testing::trackpadScroll({100, 100}, {}, 2.1, InputPhase::Cancelled));
        require(
            recorder.states.empty() && pan->state() != GestureState::Began, "A cancelled rest began the pan"
        );
    }
}

void transformEventAccumulates() {
    detail::TransformEvent event(1);
    const auto root = std::make_shared<View>();
    event.setHIDEvent(testing::pinchTransform({}, 0.2, 1, InputPhase::Began), root, 1);
    require(event.phase() == TransformPhase::Began, "A scale Began did not begin the event");
    event.setHIDEvent(testing::rotationTransform({}, 0.1, 1.01, InputPhase::Began), root, 1);
    event.setHIDEvent(testing::pinchTransform({}, 0.3, 1.02, InputPhase::Changed), root, 1);
    near(event.scale(), 1.5, "The scale did not accumulate");
    near(event.rotation(), 0.1, "The rotation was lost");
    require(event.phase() == TransformPhase::Changed, "A changed component did not change the event");
    event.setHIDEvent(testing::pinchTransform({}, 0, 1.03, InputPhase::Ended), root, 1);
    require(
        event.phase() == TransformPhase::Began, "A component still beginning did not keep the event began"
    );
    event.setHIDEvent(testing::rotationTransform({}, 0, 1.04, InputPhase::Ended), root, 1);
    require(event.phase() == TransformPhase::Ended, "Every component ended but not the event");
    // The next input after an end starts over.
    event.setHIDEvent(testing::pinchTransform({}, -0.5, 2, InputPhase::Began), root, 2);
    near(event.scale(), 1 / (1.9 * std::pow(0.5, 1.1) + 1), "A shrinking scale's formula");
    near(event.rotation(), 0, "An ended event kept its rotation");
    auto cancel = testing::pinchTransform({}, 0, 2.1, InputPhase::Cancelled);
    cancel.rotationPhase = InputPhase::Cancelled;
    cancel.translationPhase = InputPhase::Cancelled;
    event.setHIDEvent(cancel, root, 2.1);
    require(event.phase() == TransformPhase::Cancelled, "Every component cancelled but not the event");
}

// The pinch and rotation drivers' transformChangedWithEvent:.
void pinchAndRotationFromTransforms() {
    Fixture f;
    auto pinch = std::make_shared<PinchGestureRecognizer>();
    auto rotation = std::make_shared<RotationGestureRecognizer>();
    pinch->setSimultaneousRecognition([](auto) { return true; });
    rotation->setSimultaneousRecognition([](auto) { return true; });
    f.left->addGestureRecognizer(pinch);
    f.left->addGestureRecognizer(rotation);
    Recorder pinchStates(pinch);
    Recorder rotationStates(rotation);
    f.dispatcher->dispatchTransform(testing::pinchTransform({50, 60}, 0.1, 1, InputPhase::Began));
    require(pinchStates.states.empty(), "A transform's Began began the pinch");
    f.dispatcher->dispatchTransform(testing::pinchTransform({50, 60}, 0.1, 1.02, InputPhase::Changed));
    require(
        pinchStates.states == std::vector{GestureState::Began}, "A transform's change did not begin the pinch"
    );
    near(pinch->scale(), 1.2, "The pinch's scale");
    near(pinch->velocity(), 0.2 / 0.02, "The pinch's velocity", 1e-9);
    near(pinch->locationInView()->x, 50, "The pinch's anchor");
    // A rotation under 1° does not begin; past it the rotation reports the event's rotation negated.
    f.dispatcher->dispatchTransform(testing::rotationTransform({50, 60}, 0.01, 1.03, InputPhase::Began));
    f.dispatcher->dispatchTransform(testing::rotationTransform({50, 60}, 0.005, 1.04, InputPhase::Changed));
    require(rotationStates.states.empty(), "The rotation began within its hysteresis");
    f.dispatcher->dispatchTransform(testing::rotationTransform({50, 60}, 0.1, 1.05, InputPhase::Changed));
    require(rotationStates.states == std::vector{GestureState::Began}, "The rotation did not begin");
    near(rotation->rotation(), -0.115, "The rotation's value");
    f.dispatcher->dispatchTransform(testing::pinchTransform({50, 60}, 0, 1.06, InputPhase::Ended));
    f.dispatcher->dispatchTransform(testing::rotationTransform({50, 60}, 0, 1.07, InputPhase::Ended));
    require(pinchStates.states.back() == GestureState::Ended, "The pinch did not end");
    require(rotationStates.states.back() == GestureState::Ended, "The rotation did not end");
    f.dispatcher->update(1.2);
    // An end without recognition fails.
    auto lonely = std::make_shared<PinchGestureRecognizer>();
    f.right->addGestureRecognizer(lonely);
    Recorder lonelyStates(lonely);
    f.dispatcher->dispatchTransform(testing::pinchTransform({300, 60}, 0, 2, InputPhase::Began));
    f.dispatcher->dispatchTransform(testing::pinchTransform({300, 60}, 0, 2.1, InputPhase::Ended));
    require(
        lonelyStates.states.empty() && lonely->state() != GestureState::Ended, "An unrecognized pinch ended"
    );
}
} // namespace

int main() {
    try {
        scrollEventPhasesAndTypes();
        adjustedDeltas();
        hitTestingIsCached();
        panScrollPath();
        transformEventAccumulates();
        pinchAndRotationFromTransforms();
        std::cout << "Scroll event tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
