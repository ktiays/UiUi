//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include <functional>
#include <memory>
#include <optional>

namespace uiui {
class View;
} // namespace uiui

namespace uiui::detail::contextMenu {

class ClickInteractionDriver;

// The events a click driver reports to its delegate.
enum class ClickInteractionDriverEvent { ClickedDown = 1, ClickedUp = 2, Ended = 3 };

enum class ClickInteractionDriverBeginResult { Begin = 0, Cancel = 2 };

class ClickInteractionDriverDelegate {
    public:
    virtual ~ClickInteractionDriverDelegate() = default;

    // clickDriver:shouldBegin:.
    virtual void clickDriverShouldBegin(
        ClickInteractionDriver &driver,
        const std::function<void(ClickInteractionDriverBeginResult)> &completion
    ) = 0;

    // clickDriver:didUpdateHighlightProgress:.
    virtual void clickDriverDidUpdateHighlightProgress(ClickInteractionDriver &driver, double progress) {}

    // clickDriver:didPerformEvent:.
    virtual void
    clickDriverDidPerformEvent(ClickInteractionDriver &driver, ClickInteractionDriverEvent event) = 0;
};

// _UIClickInteractionDriving: common interface implemented by click drivers (long-press timeout and
// secondary click) managed by ClickPresentationInteraction.
class ClickInteractionDriver : public std::enable_shared_from_this<ClickInteractionDriver> {
    public:
    virtual ~ClickInteractionDriver() = default;

    virtual void setDelegate(const std::shared_ptr<ClickInteractionDriverDelegate> &delegate) = 0;

    virtual std::shared_ptr<View> view() const = 0;

    virtual void setView(const std::shared_ptr<View> &view) = 0;

    // 0 for rich (long press), 1 for compact (secondary click).
    virtual unsigned driverStyle() const = 0;

    // Secondary click presents immediately on ClickedDown; long press highlights from Began through
    // ClickedDown and presents on ClickedUp (either on finger lift after clickDownDuration or
    // automatically at clickTimeoutDuration).
    virtual bool presentsOnClickedUp() const {
        return false;
    }

    virtual double highlightProgress() const {
        return 0;
    }

    virtual bool isActive() const {
        return false;
    }

    virtual std::optional<ipr::Point> locationInCoordinateSpace(const std::shared_ptr<View> &space) const = 0;

    virtual void cancelInteraction() = 0;
};

} // namespace uiui::detail::contextMenu
