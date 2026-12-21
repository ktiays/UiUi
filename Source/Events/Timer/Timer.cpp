//
//  Created by ktiays on 2026/11/9.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Events/EventDispatcher.h"
#include <utility>

namespace uiui {

namespace {
// NSTimer's documented replacement for an interval of zero or less.
constexpr double minimumInterval = 0.0001;
} // namespace

Timer::Timer(double interval, bool repeats, Block block)
    : interval_(interval > 0 ? interval : minimumInterval), repeats_(repeats), block_(std::move(block)) {}

std::shared_ptr<Timer> Timer::create(double interval, bool repeats, Block block) {
    return std::shared_ptr<Timer>(new Timer(interval, repeats, std::move(block)));
}

std::optional<double> Timer::fireDate() const {
    if (!scheduled_) {
        return std::nullopt;
    }
    return fireDate_;
}

void Timer::invalidate() {
    if (!valid_) {
        return;
    }
    valid_ = false;
    const auto lifetime = shared_from_this();
    if (const auto dispatcher = dispatcher_.lock()) {
        dispatcher->removeTimer(*this);
    }
    scheduled_ = false;
    dispatcher_.reset();
    block_ = nullptr;
}

} // namespace uiui
