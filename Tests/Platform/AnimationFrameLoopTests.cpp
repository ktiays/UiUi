//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// The browser host's requestAnimationFrame loop (detail::AnimationFrameLoop): it pauses when no redraw and no
// update is pending and resumes on every source of change, as the Apple hosts' display links do.

#include "Platform/Internal/FrameTargetClock.h"
#include "Platform/Web/Internal/AnimationFrameLoop.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using Loop = uiui::detail::AnimationFrameLoop;

void require(bool value, const std::string &message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

// The host starts the loop by waking it; a paused loop is requested again on a wake, a running one is not.
void wakesAndPauses() {
    Loop loop;
    require(!loop.isRunning(), "A new loop ran");
    require(loop.wake(), "The first wake did not request the loop");
    require(loop.takeResumed(), "The first tick was not a resumption");
    require(!loop.takeResumed(), "The resumption was not cleared");
    require(!loop.wake(), "A wake of a running loop requested it again");
    // Pending work keeps it running.
    for (int tick = 0; tick < 10; ++tick) {
        require(loop.continueAfterTick(true), "Pending work paused the loop");
    }
    // The tick after the last frame still runs, so WebGPU's callbacks for it arrive; the next idle one
    // pauses.
    require(loop.continueAfterTick(false), "The tick after the last frame paused the loop");
    require(!loop.continueAfterTick(false), "Two idle ticks did not pause the loop");
    require(!loop.isRunning(), "A paused loop ran");
    // Input, a redraw request or a resize wakes it, and the first tick spans the pause.
    require(loop.wake(), "A wake did not resume the paused loop");
    require(loop.takeResumed(), "The resumed tick was not marked");
    require(loop.continueAfterTick(false), "A resumed loop paused at once");
}

// A wake while running counts the idle ticks anew: the loop runs two ticks past the latest input.
void wakeResetsIdleTicks() {
    Loop loop;
    loop.wake();
    require(loop.continueAfterTick(false), "The first idle tick paused the loop");
    require(!loop.wake(), "A wake of a running loop requested it");
    require(loop.continueAfterTick(false), "An idle tick after a wake paused the loop");
    require(!loop.continueAfterTick(false), "The loop did not pause");
}

// A stopped loop (a failed host, a lost device) ignores wakes.
void stopEndsTheLoop() {
    Loop loop;
    loop.wake();
    loop.stop();
    require(!loop.isRunning() && loop.isStopped(), "Stop did not end the loop");
    require(!loop.wake(), "A stopped loop was requested again");
    require(!loop.continueAfterTick(true), "A stopped loop continued");
}

// A dropped frame or refresh-rate change must never collapse targetTimestamp into a sub-millisecond step
// or move it backwards.
void targetClockSurvivesDroppedFramesAndRateChanges() {
    uiui::detail::FrameTargetClock clock;
    double time = 1.0;
    double previous = clock.targetTimestamp(time);
    for (int tick = 0; tick < 6; ++tick) {
        time += 1.0 / 60.0;
        const double target = clock.targetTimestamp(time);
        const double delta = target - previous;
        require(std::abs(delta - 1.0 / 60.0) < 1e-9, "Steady 60 Hz target step drifted");
        previous = target;
    }
    // Single dropped 60 Hz frame followed by a normal recovery frame (exact 33.0 ms -> 16.7 ms sequence).
    time += 0.033;
    const double dropped = clock.targetTimestamp(time);
    require(std::abs((dropped - previous) - 0.033) < 1e-9, "Dropped frame inflated target step");
    previous = dropped;
    time += 0.0167;
    const double recovered = clock.targetTimestamp(time);
    require(std::abs((recovered - previous) - 0.0167) < 1e-4, "Recovery frame compressed target step");
    previous = recovered;

    // Switching from 60 Hz to 120 Hz steps down smoothly without collapsing targetTimestamp.
    for (int tick = 0; tick < 12; ++tick) {
        time += 1.0 / 120.0;
        const double target = clock.targetTimestamp(time);
        const double delta = target - previous;
        require(delta >= 0.74 / 120.0, "60 Hz to 120 Hz transition collapsed targetTimestamp");
        previous = target;
    }
    require(std::abs(clock.frameInterval() - 1.0 / 120.0) < 1e-6, "Clock did not converge to 120 Hz");

    // Pausing and resuming keeps the converged 120 Hz interval.
    clock.markPaused();
    time += 2.0;
    previous = clock.targetTimestamp(time);
    time += 1.0 / 120.0;
    const double afterResume = clock.targetTimestamp(time);
    require(
        std::abs((afterResume - previous) - 1.0 / 120.0) < 1e-6, "Pause and resume reset the 120 Hz interval"
    );
    previous = afterResume;

    // A single 25 ms hitch at 120 Hz neither goes backwards nor collapses on recovery.
    time += 0.025;
    previous = clock.targetTimestamp(time);
    time += 1.0 / 120.0;
    const double afterHitch = clock.targetTimestamp(time);
    require(
        std::abs((afterHitch - previous) - 1.0 / 120.0) < 1e-6,
        "120 Hz hitch recovery compressed targetTimestamp"
    );
    previous = afterHitch;

    // Sustained 60 Hz frames eventually move the estimated interval back to 60 Hz.
    for (int tick = 0; tick < 12; ++tick) {
        time += 1.0 / 60.0;
        const double target = clock.targetTimestamp(time);
        const double delta = target - previous;
        require(delta >= 1.0 / 60.0 - 1e-9 && delta <= 1.26 / 60.0, "120 Hz to 60 Hz step out of bounds");
        previous = target;
    }
    require(std::abs(clock.frameInterval() - 1.0 / 60.0) < 1e-6, "Clock did not converge back to 60 Hz");
}
} // namespace

int main() {
    try {
        wakesAndPauses();
        wakeResetsIdleTicks();
        stopEndsTheLoop();
        targetClockSurvivesDroppedFramesAndRateChanges();
        std::cout << "Animation frame loop tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
