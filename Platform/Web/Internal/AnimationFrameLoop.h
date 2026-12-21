//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

namespace uiui::detail {

// The browser host's requestAnimationFrame loop, which runs only while something can change, as the Apple
// hosts' display links do: it pauses after `idleTicksBeforePause` ticks in a row found no pending redraw and
// no pending update, and every source of change (an input event, a redraw request, a resize, an appearance
// change) wakes it again. The tick after a frame still runs, so the callbacks WebGPU delivers inside
// `processEvents` for that frame's work arrive before the loop pauses.
class AnimationFrameLoop {
    public:
    static constexpr int idleTicksBeforePause = 2;

    bool isRunning() const {
        return running_;
    }

    // A source of change: true when the loop was paused and the host must request it again. A running loop
    // counts its idle ticks anew.
    bool wake() {
        idleTicks_ = 0;
        if (running_ || stopped_) {
            return false;
        }
        running_ = true;
        resumed_ = true;
        return true;
    }

    // After a tick that found work pending or not: whether the loop continues (false pauses it until the next
    // wake).
    bool continueAfterTick(bool pending) {
        if (!running_) {
            return false;
        }
        idleTicks_ = pending ? 0 : idleTicks_ + 1;
        if (idleTicks_ >= idleTicksBeforePause) {
            running_ = false;
            return false;
        }
        return true;
    }

    // Whether this is the first tick since the loop resumed: its interval to the previous tick spans the
    // pause, not a frame. Clears it.
    bool takeResumed() {
        const bool resumed = resumed_;
        resumed_ = false;
        return resumed;
    }

    // Ends the loop for good (the host failed or lost its device); later wakes do nothing.
    void stop() {
        running_ = false;
        stopped_ = true;
    }

    bool isStopped() const {
        return stopped_;
    }

    private:
    bool running_ = false;
    bool resumed_ = false;
    bool stopped_ = false;
    int idleTicks_ = 0;
};

} // namespace uiui::detail
