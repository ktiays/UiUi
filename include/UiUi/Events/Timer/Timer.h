//
//  Created by ktiays on 2026/11/9.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace uiui {

class EventDispatcher;

// A timer on the owning thread, for the delays UIKit schedules on the main run loop (NSTimer,
// -performSelector:withObject:afterDelay:). UiUi has no run loop: a timer is scheduled in the event
// dispatcher of a window (EventDispatcher::addTimer) and measured on that dispatcher's clock, the timestamps
// of its input frames and display updates. The dispatcher fires a timer from the path its gesture recognizers
// use for their deadlines: when an input frame or a display update reaches the timer's fire date, before that
// input is delivered or the update's animations run. A scheduled timer keeps the host's display updates
// coming (WindowScene::hasPendingUpdates) and requests the next one when it is scheduled, as the gesture
// coordinator does when it has work left outside an event.
//
// The dispatcher retains a timer while it is scheduled; a timer retains its block, so a block that must not
// keep its owner alive captures it weakly. A non-repeating timer is invalidated before its block runs. A
// repeating timer fires once per input or update even when several intervals passed, then moves its fire date
// past the current time by whole intervals. There are no threads: every call belongs to the owning thread.
class Timer final : public std::enable_shared_from_this<Timer> {
    public:
    using Block = std::function<void(Timer &)>;

    // An unscheduled timer that fires `interval` seconds after it is scheduled, and every `interval` seconds
    // after that when it repeats. An interval of zero or less becomes 0.1 milliseconds, as NSTimer's does.
    static std::shared_ptr<Timer> create(double interval, bool repeats, Block block);

    Timer(const Timer &) = delete;

    Timer &operator=(const Timer &) = delete;

    double timeInterval() const {
        return interval_;
    }

    bool repeats() const {
        return repeats_;
    }

    // The dispatcher time at which the timer fires next, while it is scheduled.
    std::optional<double> fireDate() const;

    // True until the timer is invalidated or, for a non-repeating timer, fires.
    bool isValid() const {
        return valid_;
    }

    // Unschedules the timer; its block is not run again. Invalidating an invalid timer does nothing.
    void invalidate();

    // Whether a non-repeating timer runs its block when its dispatcher is destroyed before the fire date,
    // for work that must happen eventually (a delayed perform on UIKit's run loop outlives any window). Off
    // by default: a dispatcher that goes away unschedules its timers, which stay valid and can be scheduled
    // again. Such a block runs from the dispatcher's destructor and must not reach the dispatcher.
    bool firesOnTeardown() const {
        return firesOnTeardown_;
    }

    void setFiresOnTeardown(bool fires) {
        firesOnTeardown_ = fires;
    }

    private:
    friend class EventDispatcher;

    Timer(double interval, bool repeats, Block block);

    double interval_ = 0;
    bool repeats_ = false;
    bool valid_ = true;
    bool scheduled_ = false;
    bool firesOnTeardown_ = false;
    double fireDate_ = 0;
    // The order the dispatcher scheduled timers in, which breaks ties between equal fire dates.
    uint64_t sequence_ = 0;
    Block block_;
    std::weak_ptr<EventDispatcher> dispatcher_;
};

} // namespace uiui
