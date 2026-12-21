//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// The browser host's reading of wheel and Safari gesture events (detail::WheelEventInterpreter), and the
// scroll view driven by trackpad streams shaped as Chrome on macOS reports them.

#include "Platform/Web/Internal/WheelEventInterpreter.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Internal/ScrollEvent/ScrollEvent.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include <cmath>
#include <iostream>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>

namespace {
using Interpreter = uiui::detail::WheelEventInterpreter;
using uiui::InputPhase;
using uiui::ScrollFrame;
using uiui::TransformFrame;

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

Interpreter::Wheel pixels(double deltaY, double time, double wheelDeltaY = 0) {
    Interpreter::Wheel wheel;
    wheel.location = {10, 20};
    wheel.delta = {0, deltaY};
    wheel.wheelDelta = {0, wheelDeltaY};
    wheel.timestamp = time;
    wheel.pageHeight = 700;
    return wheel;
}

const ScrollFrame &scroll(const std::vector<Interpreter::Frame> &frames, size_t index = 0) {
    require(index < frames.size(), "Missing frame");
    const auto *frame = std::get_if<ScrollFrame>(&frames[index]);
    require(frame != nullptr, "Not a scroll frame");
    return *frame;
}

void classification() {
    Interpreter interpreter;
    // Lines and pages are discrete, scaled to points and negated.
    auto lines = pixels(3, 1);
    lines.mode = Interpreter::DeltaMode::Line;
    auto frames = interpreter.wheel(lines);
    const auto &line = scroll(frames);
    require(line.source == uiui::ScrollSource::Mouse && !line.hasDigitizerSurface, "Lines were not discrete");
    near(line.delta.y, -48, "A line is 16 points");
    require(line.phase == InputPhase::Began, "The first wheel did not begin");
    auto page = pixels(1, 1.01);
    page.mode = Interpreter::DeltaMode::Page;
    frames = interpreter.wheel(page);
    near(scroll(frames).delta.y, -700, "A page is the canvas's height");
    require(scroll(frames).phase == InputPhase::Changed, "The next wheel did not change the sequence");
    // Pixels: fractional or non-notched wheelDelta is continuous; a notched integral one discrete.
    require(Interpreter::isContinuous(pixels(1.5, 0)), "A fractional delta was not continuous");
    require(Interpreter::isContinuous(pixels(4, 0, -12)), "A non-notched wheelDelta was not continuous");
    require(!Interpreter::isContinuous(pixels(100, 0, -120)), "A notched wheel was not discrete");
    require(!Interpreter::isContinuous(pixels(200, 0, -240)), "Two notches were not discrete");
    // Within a continuous sequence a notched-looking event (Chrome's wheelDelta is three times a trackpad's
    // delta) stays continuous.
    {
        Interpreter trackpad;
        trackpad.wheel(pixels(12, 0.5, -36));
        const auto notched = trackpad.wheel(pixels(40, 0.508, -120));
        require(
            notched.size() == 1 && scroll(notched).phase == InputPhase::Changed &&
                scroll(notched).hasDigitizerSurface,
            "A notched-looking trackpad event ended the continuous sequence"
        );
    }
    // A sequence of another type ends the running one.
    frames = interpreter.wheel(pixels(1.5, 1.02));
    require(frames.size() == 3, "A type change did not end the sequence");
    require(scroll(frames, 0).phase == InputPhase::Ended, "The discrete sequence did not end");
    // A continuous sequence begins in place (a continuous Began only places the pan) and changes by the
    // first event's delta.
    require(
        scroll(frames, 1).phase == InputPhase::Began && scroll(frames, 1).hasDigitizerSurface &&
            scroll(frames, 1).delta.y == 0,
        "The continuous sequence did not begin in place"
    );
    require(scroll(frames, 2).phase == InputPhase::Changed, "The first event did not change the sequence");
    near(scroll(frames, 2).delta.y, -1.5, "The first event's delta");
    // A pause ends the sequence.
    require(interpreter.tick(1.1).empty(), "A sequence ended before its pause");
    frames = interpreter.tick(1.17);
    require(
        frames.size() == 1 && scroll(frames).phase == InputPhase::Ended, "A pause did not end the sequence"
    );
}

// A trackpad's wheel events shaped as Chrome on macOS reports them (Chromium's event builder; to be checked
// against a `?wheelLog` recording): whole pixels (the remainder carries to the next event), wheelDelta three
// times the delta and of the opposite sign, page deltas positive downwards, at the
// trackpad's rate during the fingers' movement and at the display's during the system's inertia.
struct TrackpadStream {
    double time = 1;
    double hz = 120;
    double remainder = 0;
    std::vector<Interpreter::Wheel> events;

    // One interval at `speed` points per second (positive scrolls the page down).
    void move(double speed) {
        time += 1 / hz;
        const double exact = speed / hz + remainder;
        const double delta = std::round(exact);
        remainder = exact - delta;
        if (delta != 0) {
            events.push_back(pixels(delta, time, -3 * delta));
        }
    }

    // The system's inertia from `speed`, decaying by `factor` per interval until under half a point.
    void inertia(double speed, double factor) {
        while (std::abs(speed) / hz >= 0.5) {
            speed *= factor;
            move(speed);
        }
    }
};

struct ScrollFixture {
    std::shared_ptr<uiui::View> root = std::make_shared<uiui::View>();
    std::shared_ptr<uiui::ScrollView> view = std::make_shared<uiui::ScrollView>();
    std::shared_ptr<uiui::EventDispatcher> dispatcher;

    ScrollFixture() {
        root->setFrame({0, 0, 320, 600});
        view->setFrame({0, 0, 320, 600});
        root->addSubview(view);
        view->setContentSize({320, 40000});
        view->layoutIfNeeded();
        dispatcher = uiui::EventDispatcher::create(root);
    }

    void send(const std::vector<Interpreter::Frame> &frames) {
        for (const auto &frame : frames) {
            dispatcher->dispatchScroll(std::get<ScrollFrame>(frame));
        }
    }

    bool isOverscrolled(ipr::Point pageDelta) const {
        const ipr::Point delta{-pageDelta.x, -pageDelta.y};
        for (const auto &recognizer : dispatcher->scrollEvent()->keptGestureRecognizers()) {
            const auto scrollView = std::dynamic_pointer_cast<uiui::ScrollView>(recognizer->view());
            if (!scrollView || !scrollView->isTracking()) {
                continue;
            }
            const auto offset = scrollView->contentOffset();
            const auto minimum = scrollView->minimumContentOffset();
            const auto maximum = scrollView->maximumContentOffset();
            if ((delta.x > 0 && offset.x < minimum.x - 0.5) || (delta.x < 0 && offset.x > maximum.x + 0.5) ||
                (delta.y > 0 && offset.y < minimum.y - 0.5) || (delta.y < 0 && offset.y > maximum.y + 0.5)) {
                return true;
            }
        }
        return false;
    }
};

struct Phases {
    size_t began = 0;
    size_t ended = 0;
    bool discrete = false;
};

Phases countPhases(const std::vector<Interpreter::Frame> &frames, Phases phases = {}) {
    for (const auto &frame : frames) {
        const auto &scrollFrame = std::get<ScrollFrame>(frame);
        phases.began += scrollFrame.phase == InputPhase::Began;
        phases.ended += scrollFrame.phase == InputPhase::Ended;
        phases.discrete = phases.discrete || !scrollFrame.hasDigitizerSurface;
    }
    return phases;
}

// A fling: the fingers speed up to `peak` and lift; the system's inertia follows. The content follows the
// fingers point for point, the scroll ends a few inertia events after the lift, the rest of the inertia is
// swallowed, and the scroll view decelerates by itself from about the inertia's speed.
void fling(double hz, double peak, double inertiaFactor) {
    TrackpadStream stream;
    stream.hz = hz;
    const int ramp = static_cast<int>(hz / 12);
    for (int index = 1; index <= ramp; ++index) {
        stream.move(peak * index / ramp);
    }
    for (double jitter : {1.0, 1.04, 0.97, 1.02, 0.99}) {
        stream.move(peak * jitter);
    }
    const size_t fingerEvents = stream.events.size();
    stream.inertia(peak, inertiaFactor);
    Interpreter interpreter;
    ScrollFixture fixture;
    Phases phases;
    double fingerTravel = 0;
    double offsetAtLift = 0;
    std::optional<size_t> endIndex;
    double handoverSpeed = 0;
    double endTime = 0;
    for (size_t index = 0; index < stream.events.size(); ++index) {
        const auto &event = stream.events[index];
        const auto frames = interpreter.wheel(event);
        phases = countPhases(frames, phases);
        fixture.send(frames);
        if (index < fingerEvents) {
            fingerTravel += event.delta.y;

            require(phases.ended == 0, "The fingers' scroll ended");
            if (index + 1 == fingerEvents) {
                offsetAtLift = fixture.view->contentOffset().y;
            }
        } else if (!endIndex && phases.ended == 1) {
            endIndex = index;
            endTime = event.timestamp;
            handoverSpeed = event.delta.y / (event.timestamp - stream.events[index - 1].timestamp);
            require(!frames.empty(), "The handover event was swallowed");
        } else if (endIndex) {
            require(frames.empty(), "The inertia after the handover was not swallowed");
        }
    }
    require(!phases.discrete, "A trackpad event was taken for a wheel notch");
    require(phases.began == 1, "The fling began more than once");
    require(endIndex.has_value(), "The inertia did not end the scroll");
    require(
        *endIndex >= fingerEvents && *endIndex <= fingerEvents + Interpreter::inertiaSteps + 2,
        "The inertia ended the scroll at event " + std::to_string(*endIndex - fingerEvents) +
            " after the lift"
    );
    // UIScrollViewPanGestureRecognizer's 10-point hysteresis, then point for point.
    near(offsetAtLift, fingerTravel - 10, "The content did not follow the fingers", 1e-6);
    require(fixture.view->isDecelerating(), "The scroll view did not decelerate after the handover");
    const double offset = fixture.view->contentOffset().y;
    fixture.view->updateAnimations(endTime + 1.0 / 60);
    const double speed = (fixture.view->contentOffset().y - offset) * 60;
    require(
        speed > handoverSpeed * 0.7 && speed < handoverSpeed * 1.3,
        "The deceleration did not continue the inertia: " + std::to_string(speed) + " against " +
            std::to_string(handoverSpeed)
    );
    require(interpreter.tick(stream.time + Interpreter::pause).empty(), "A swallowed inertia ended again");
}

// A drag at an uneven speed (`scale` times 650 points per second) whose deltas decay several times in a row,
// ending with the fingers stopping and resting: the scroll never ends while the fingers move, ends a pause
// after they stop, and the late end releases no velocity.
void dragAndRest(double scale) {
    TrackpadStream stream;
    // A finger's samples are uneven: a deterministic jitter of up to 15 %.
    uint32_t seed = 12345;
    const auto jitter = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return 0.85 + 0.3 * (seed >> 8) / double(1u << 24);
    };
    for (int index = 0; index < 120; ++index) {
        stream.move(650 * scale * jitter());
    }
    // Five decays in a row after a speed-up: a three-decay rule takes them for inertia.
    for (double speed : {600.0, 900.0, 860.0, 810.0, 770.0, 740.0, 720.0, 780.0}) {
        stream.move(speed * scale);
    }
    // The fingers stop within 50 ms.
    for (double speed : {500.0, 300.0, 150.0, 60.0}) {
        stream.move(speed * scale);
    }
    Interpreter interpreter;
    ScrollFixture fixture;
    Phases phases;
    double travel = 0;
    for (const auto &event : stream.events) {
        travel += event.delta.y;
        const auto frames = interpreter.wheel(event);
        phases = countPhases(frames, phases);
        fixture.send(frames);
    }
    require(phases.began == 1 && phases.ended == 0, "The drag ended while the fingers moved");
    near(fixture.view->contentOffset().y, travel - 10, "The content did not follow the fingers", 1e-6);
    const double last = stream.events.back().timestamp;
    require(interpreter.tick(last + 0.1).empty(), "The drag ended before its pause");
    const auto end = interpreter.tick(last + Interpreter::pause + 0.005);
    require(countPhases(end).ended == 1, "The pause did not end the drag");
    fixture.send(end);
    require(!fixture.view->isDecelerating(), "Content that rested was thrown at the late end");
    near(fixture.view->contentOffset().y, travel - 10, "The late end moved the content", 1e-6);
}

// Fingers touching the surface during the swallowed inertia stop it: the next movement begins a new scroll
// that catches the deceleration. A coalesced inertia event (two intervals' delta at once) stays swallowed;
// a reversal begins a new scroll.
void catchDuringInertia() {
    TrackpadStream stream;
    for (int index = 1; index <= 10; ++index) {
        stream.move(3600.0 * index / 10);
    }
    const size_t lift = stream.events.size();
    stream.inertia(3600, 0.975);
    stream.events.resize(lift + 14);
    Interpreter interpreter;
    ScrollFixture fixture;
    Phases phases;
    for (const auto &event : stream.events) {
        const auto frames = interpreter.wheel(event);
        phases = countPhases(frames, phases);
        fixture.send(frames);
    }
    require(phases.ended == 1, "The inertia did not end the scroll");
    require(fixture.view->isDecelerating(), "The scroll view did not decelerate");
    // Chrome coalesces two inertia events when the page is busy: one event, both deltas, the later time.
    const auto &previous = stream.events.back();
    double time = previous.timestamp + 2.0 / 120;
    auto frames = interpreter.wheel(pixels(previous.delta.y * 1.9, time, -3 * previous.delta.y * 1.9));
    require(frames.empty(), "A coalesced inertia event was not swallowed");
    // The fingers touch: the system's inertia stops; 80 ms later they move again, slowly at first.
    time += 0.08;
    frames = interpreter.wheel(pixels(2, time, -6));
    require(
        frames.size() == 2 && scroll(frames).phase == InputPhase::Began, "A new movement did not begin anew"
    );
    fixture.send(frames);
    require(fixture.view->isTracking(), "The new scroll did not catch the deceleration");
    for (double delta : {4.0, 7.0, 9.0}) {
        frames = interpreter.wheel(pixels(delta, time += 1.0 / 120, -3 * delta));
        require(frames.size() == 1 && scroll(frames).phase == InputPhase::Changed, "The new scroll changed");
        fixture.send(frames);
    }
    // A reversal during swallowed inertia begins a new scroll as well.
    Interpreter reversal;
    for (const auto &event : stream.events) {
        reversal.wheel(event);
    }
    frames = reversal.wheel(pixels(-3, stream.events.back().timestamp + 1.0 / 120, 9));
    require(frames.size() == 2 && scroll(frames).phase == InputPhase::Began, "A reversal did not begin");
    // Events without a delta change nothing.
    require(reversal.wheel(pixels(0, stream.events.back().timestamp + 2.0 / 120)).empty(), "A zero delta");
}

// Fingers that slow down smoothly look like the system's inertia, and the scroll is handed over; when they
// keep moving, their events leave the inertia's decay and begin a new scroll within a few events.
void smoothSlowdownRecovers() {
    TrackpadStream stream;
    for (int index = 1; index <= 10; ++index) {
        stream.move(3000.0 * index / 10);
    }
    double speed = 3000;
    for (int index = 0; index < 10; ++index) {
        stream.move(speed *= 0.975);
    }
    const size_t steady = stream.events.size();
    for (int index = 0; index < 30; ++index) {
        stream.move(speed);
    }
    Interpreter interpreter;
    std::optional<size_t> handover;
    std::optional<size_t> resumed;
    for (size_t index = 0; index < stream.events.size(); ++index) {
        const auto frames = interpreter.wheel(stream.events[index]);
        const auto phases = countPhases(frames);
        if (phases.ended && !handover) {
            handover = index;
        } else if (handover && phases.began && !resumed) {
            resumed = index;
        } else if (resumed) {
            require(
                frames.size() == 1 && scroll(frames).phase == InputPhase::Changed,
                "The resumed scroll stopped"
            );
        }
    }
    require(handover && *handover < steady, "The smooth slowdown was not handed over");
    require(resumed.has_value(), "The fingers' steady movement stayed swallowed");
    // Within 10 events (83 ms at 120 Hz), while the deceleration runs at nearly the fingers' speed.
    require(
        *resumed - steady <= 10, "The steady movement was swallowed for " + std::to_string(*resumed - steady)
    );
}

// A slow inertia (under the scroll view's release speed) is followed to its end: no abrupt stop.
void slowInertiaIsFollowed() {
    TrackpadStream stream;
    for (int index = 1; index <= 8; ++index) {
        stream.move(350);
    }
    stream.inertia(350, 0.97);
    Interpreter interpreter;
    Phases phases;
    size_t moving = 0;
    for (const auto &event : stream.events) {
        const auto frames = interpreter.wheel(event);
        phases = countPhases(frames, phases);
        moving += !frames.empty();
    }
    require(phases.ended == 0 && moving == stream.events.size(), "A slow inertia was cut off");
    require(countPhases(interpreter.tick(stream.time + Interpreter::pause)).ended == 1, "It did not end");
}

// Safari rounds Event.timeStamp to whole milliseconds without cross-origin isolation, and Chromium's IPC
// adds millisecond jitter and occasional coalesced multi-tick events: neither prevents inertia handover or
// breaks an uneven finger drag.
void browserTimestampJitter() {
    const auto quantizeMilliseconds = [](std::vector<Interpreter::Wheel> &events) {
        double last = 0;
        for (auto &event : events) {
            last = std::max(last, std::round(event.timestamp * 1000) / 1000);
            event.timestamp = last;
        }
    };
    const auto addChromeJitter = [](std::vector<Interpreter::Wheel> &events, uint32_t seed, bool coalesce) {
        std::vector<Interpreter::Wheel> result;
        double last = 0;
        for (size_t index = 0; index < events.size(); ++index) {
            seed = seed * 1664525u + 1013904223u;
            const double offset = ((seed >> 8) / double(1u << 24) * 2 - 1) * 0.0011;
            auto event = events[index];
            if (coalesce && index > 16 && index % 9 == 0 && index + 1 < events.size()) {
                auto merged = events[index + 1];
                merged.delta.x += event.delta.x;
                merged.delta.y += event.delta.y;
                merged.wheelDelta.x += event.wheelDelta.x;
                merged.wheelDelta.y += event.wheelDelta.y;
                last = std::max(last + 0.0001, merged.timestamp + offset);
                merged.timestamp = last;
                result.push_back(merged);
                ++index;
                continue;
            }
            last = std::max(last + 0.0001, event.timestamp + offset);
            event.timestamp = last;
            result.push_back(event);
        }
        events = std::move(result);
    };

    for (int mode = 0; mode < 2; ++mode) {
        for (double peak : {13200.0, 4800.0, 1500.0, 800.0}) {
            TrackpadStream stream;
            for (int index = 1; index <= 6; ++index) {
                stream.move(peak * index / 6);
            }
            const size_t fingerEvents = stream.events.size();
            stream.inertia(peak, 0.975);
            if (mode == 0) {
                quantizeMilliseconds(stream.events);
            } else {
                addChromeJitter(stream.events, 424242u + static_cast<uint32_t>(peak), true);
            }
            Interpreter interpreter;
            ScrollFixture fixture;
            Phases phases;
            std::optional<size_t> endIndex;
            for (size_t index = 0; index < stream.events.size(); ++index) {
                auto event = stream.events[index];
                event.overscrolled = fixture.isOverscrolled(event.delta);
                const auto frames = interpreter.wheel(event);
                phases = countPhases(frames, phases);
                fixture.send(frames);
                if (index + 2 < fingerEvents) {
                    require(phases.ended == 0, "The jittered fingers' scroll ended early");
                } else if (!endIndex && phases.ended == 1) {
                    endIndex = index;
                } else if (endIndex) {
                    require(frames.empty(), "Jittered inertia after handover was not swallowed");
                }
            }
            require(phases.began == 1 && endIndex.has_value(), "Jittered inertia did not hand over");
            require(
                *endIndex <= fingerEvents + Interpreter::inertiaSteps + 3,
                "Jittered inertia took too many events: " + std::to_string(*endIndex - fingerEvents)
            );
            require(fixture.view->isDecelerating(), "Scroll view did not decelerate after jittered handover");
        }

        // An uneven drag that stops and rests must still not false-trigger inertia under timestamp noise.
        TrackpadStream drag;
        uint32_t seed = 98765u;
        for (int index = 0; index < 90; ++index) {
            seed = seed * 1664525u + 1013904223u;
            const double factor = 0.85 + 0.3 * (seed >> 8) / double(1u << 24);
            drag.move(700 * factor);
        }
        for (double speed : {500.0, 300.0, 140.0, 60.0}) {
            drag.move(speed);
        }
        if (mode == 0) {
            quantizeMilliseconds(drag.events);
        } else {
            addChromeJitter(drag.events, 77777u, false);
        }
        Interpreter interpreter;
        Phases phases;
        for (const auto &event : drag.events) {
            phases = countPhases(interpreter.wheel(event), phases);
        }
        require(phases.began == 1 && phases.ended == 0, "Jittered drag ended while fingers moved");
    }
}

// Pulling down past the top edge at slight, moderate or fast speeds ends promptly after the fingers lift,
// swallows the system's remaining momentum and lets the scroll view bounce back to zero without holding the
// rubber band out.
void overscrollBounceBack() {
    for (double pullSpeed : {220.0, 260.0, 350.0, 600.0, 1200.0, 13200.0}) {
        TrackpadStream stream;
        const int fingerCount = pullSpeed > 5000 ? 4 : (pullSpeed < 300 ? 14 : 8);
        for (int index = 1; index <= fingerCount; ++index) {
            const double ramp = fingerCount <= 4 ? 1.0 : std::min(1.0, double(index) / 6);
            stream.move(-pullSpeed * ramp);
        }
        const size_t fingerEvents = stream.events.size();
        stream.inertia(-pullSpeed, 0.97);
        // Apply 1 ms timestamp quantization as Safari reports Event.timeStamp.
        double last = 0;
        for (auto &event : stream.events) {
            last = std::max(last, std::round(event.timestamp * 1000) / 1000);
            event.timestamp = last;
        }
        Interpreter interpreter;
        ScrollFixture fixture;
        Phases phases;
        std::optional<size_t> endIndex;
        double endTime = 0;
        for (size_t index = 0; index < stream.events.size(); ++index) {
            auto event = stream.events[index];
            event.overscrolled = fixture.isOverscrolled(event.delta);
            const auto frames = interpreter.wheel(event);
            phases = countPhases(frames, phases);
            fixture.send(frames);
            if (index < fingerEvents) {
                require(phases.ended == 0, "Overscroll pull ended while fingers moved");
            } else if (!endIndex && phases.ended == 1) {
                endIndex = index;
                endTime = event.timestamp;
            } else if (endIndex) {
                require(frames.empty(), "Overscroll inertia after handover was not swallowed");
            }
        }
        require(
            phases.began == 1 && endIndex.has_value(),
            "Overscroll pull did not hand over at speed " + std::to_string(pullSpeed)
        );
        require(
            *endIndex <= fingerEvents + Interpreter::inertiaSteps + 3,
            "Overscroll bounce waited too long: " + std::to_string(*endIndex - fingerEvents) + " events"
        );
        const double minimumExpectedOffset = pullSpeed > 5000 ? -350 : -120;
        require(fixture.view->contentOffset().y < 0, "Top overscroll was not negative");
        require(
            fixture.view->contentOffset().y > minimumExpectedOffset,
            "Top overscroll plunged too far: " + std::to_string(fixture.view->contentOffset().y)
        );
        require(fixture.view->isDecelerating(), "Overscrolled release did not bounce back");
        for (int step = 1; step <= 60; ++step) {
            fixture.view->updateAnimations(endTime + step / 60.0);
        }
        near(fixture.view->contentOffset().y, 0, "Scroll view did not return to top edge", 0.5);
        require(!fixture.view->isDecelerating(), "Bounce-back did not settle");
    }
}

// Diagonal trackpad scrolls round X and Y independently to whole pixels; inertia still hands over cleanly.
void diagonalFling() {
    Interpreter interpreter;
    double rawTime = 1.0;
    double remX = 0;
    double remY = 0;
    std::vector<Interpreter::Wheel> events;
    const auto push = [&](double vx, double vy) {
        rawTime += 1.0 / 120;
        const double timestamp = std::round(rawTime * 1000) / 1000;
        const double ex = vx / 120 + remX;
        const double ey = vy / 120 + remY;
        const double dx = std::round(ex);
        const double dy = std::round(ey);
        remX = ex - dx;
        remY = ey - dy;
        if (dx != 0 || dy != 0) {
            Interpreter::Wheel wheel;
            wheel.location = {10, 20};
            wheel.delta = {dx, dy};
            wheel.wheelDelta = {-3 * dx, -3 * dy};
            wheel.timestamp = timestamp;
            wheel.pageHeight = 700;
            events.push_back(wheel);
        }
    };
    for (int index = 1; index <= 8; ++index) {
        push(1800.0 * index / 8, 2400.0 * index / 8);
    }
    const size_t fingerEvents = events.size();
    double vx = 1800;
    double vy = 2400;
    while (std::hypot(vx, vy) / 120 >= 0.5) {
        vx *= 0.975;
        vy *= 0.975;
        push(vx, vy);
    }
    Phases phases;
    std::optional<size_t> endIndex;
    for (size_t index = 0; index < events.size(); ++index) {
        const auto frames = interpreter.wheel(events[index]);
        phases = countPhases(frames, phases);
        if (!endIndex && phases.ended == 1) {
            endIndex = index;
        } else if (endIndex) {
            require(frames.empty(), "Diagonal inertia after handover was not swallowed");
        }
    }
    require(phases.began == 1 && endIndex.has_value(), "Diagonal inertia did not hand over");
    require(
        *endIndex >= fingerEvents && *endIndex <= fingerEvents + Interpreter::inertiaSteps + 2,
        "Diagonal inertia ended at unexpected index"
    );
}

void pinches() {
    Interpreter interpreter;
    auto wheel = pixels(-10, 1);
    wheel.controlKey = true;
    auto frames = interpreter.wheel(wheel);
    const auto *frame = std::get_if<TransformFrame>(&frames.at(0));
    require(frame && frame->scalePhase == InputPhase::Began, "A Control wheel did not begin a pinch");
    near(frame->scaleDelta, std::exp(0.1) - 1, "The pinch's scale value");
    wheel.delta.y = 20;
    wheel.timestamp = 1.02;
    frames = interpreter.wheel(wheel);
    frame = std::get_if<TransformFrame>(&frames.at(0));
    const double scale = std::exp(0.1) * std::exp(-0.2);
    near(
        std::exp(0.1) - 1 + frame->scaleDelta,
        Interpreter::transformScaleValueForScale(scale),
        "A shrinking pinch's value"
    );
    near(
        1 / (1.9 * std::pow(-Interpreter::transformScaleValueForScale(scale), 1.1) + 1), scale, "The inverse"
    );
    frames = interpreter.tick(1.2);
    frame = std::get_if<TransformFrame>(&frames.at(0));
    require(frame && frame->scalePhase == InputPhase::Ended, "A pause did not end the pinch");
    // Safari's gestures.
    Interpreter::Gesture gesture;
    gesture.location = {5, 5};
    gesture.timestamp = 2;
    frames = interpreter.gesture(gesture);
    frame = std::get_if<TransformFrame>(&frames.at(0));
    require(
        frame && frame->scalePhase == InputPhase::Began && frame->rotationPhase == InputPhase::Began,
        "gesturestart did not begin"
    );
    gesture.phase = Interpreter::GesturePhase::Change;
    gesture.scale = 1.5;
    gesture.rotation = 90;
    frames = interpreter.gesture(gesture);
    frame = std::get_if<TransformFrame>(&frames.at(0));
    near(frame->scaleDelta, 0.5, "gesturechange's scale");
    near(frame->rotationDelta, -std::numbers::pi / 2, "gesturechange's rotation");
    // A Control wheel during a Safari gesture is dropped.
    wheel.timestamp = 2.01;
    require(interpreter.wheel(wheel).empty(), "A Control wheel during a gesture was not dropped");
    gesture.phase = Interpreter::GesturePhase::End;
    frames = interpreter.gesture(gesture);
    frame = std::get_if<TransformFrame>(&frames.at(0));
    require(frame->scalePhase == InputPhase::Ended && frame->scaleDelta == 0, "gestureend did not end");
}
} // namespace

int main() {
    try {
        classification();
        fling(120, 4800, 0.975);
        fling(60, 2400, 0.95);
        fling(120, 1500, 0.985);
        dragAndRest(1);
        dragAndRest(2.4);
        catchDuringInertia();
        smoothSlowdownRecovers();
        slowInertiaIsFollowed();
        browserTimestampJitter();
        overscrollBounceBack();
        diagonalFling();
        pinches();
        std::cout << "Wheel event interpreter tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
