//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Menus/ContextMenuInteraction/Internal/ClickInteractionDriver/ClickInteractionDriver.h"
#include "Source/Menus/ContextMenuInteraction/Internal/TouchDurationObservingGestureRecognizer/TouchDurationObservingGestureRecognizer.h"
#include <memory>
#include <vector>

namespace uiui::detail::contextMenu {

// _UILongPressTimeoutClickInteractionDriver: drives sustained touch and primary pointer long-press
// interactions, emitting highlight progress from minimumPressDuration (0.15s) through clickDownDuration
// (0.4s phone / 0.325s pad) and triggering ClickedUp automatically at clickTimeoutDuration (0.725s) or on
// finger lift after ClickedDown.
class LongPressTimeoutClickInteractionDriver final : public ClickInteractionDriver {
    public:
    static std::shared_ptr<LongPressTimeoutClickInteractionDriver> create();

    void setDelegate(const std::shared_ptr<ClickInteractionDriverDelegate> &delegate) override {
        delegate_ = delegate;
    }

    std::shared_ptr<View> view() const override {
        return view_.lock();
    }

    void setView(const std::shared_ptr<View> &view) override;

    // 0, which makes a context menu rich.
    unsigned driverStyle() const override {
        return 0;
    }

    bool presentsOnClickedUp() const override {
        return true;
    }

    double highlightProgress() const override {
        return highlightProgress_;
    }

    bool isActive() const override {
        return activeGesture_ != nullptr;
    }

    std::optional<ipr::Point> locationInCoordinateSpace(const std::shared_ptr<View> &space) const override;

    void cancelInteraction() override;

    const std::vector<std::shared_ptr<TouchDurationObservingGestureRecognizer>> &gestureRecognizers() const {
        return gestureRecognizers_;
    }

    private:
    LongPressTimeoutClickInteractionDriver() = default;

    void handleGestureRecognizer(TouchDurationObservingGestureRecognizer &gesture);

    void finishActiveGesture(bool emitEnded);

    std::weak_ptr<ClickInteractionDriverDelegate> delegate_;
    std::weak_ptr<View> view_;
    std::vector<std::shared_ptr<TouchDurationObservingGestureRecognizer>> gestureRecognizers_;
    std::shared_ptr<TouchDurationObservingGestureRecognizer> activeGesture_;
    std::shared_ptr<TouchDurationObservingGestureRecognizer> lastGesture_;
    double highlightProgress_ = 0;
    bool approved_ = false;
    bool clickedDownSent_ = false;
    bool clickedUpSent_ = false;
    bool endedSent_ = false;
};

} // namespace uiui::detail::contextMenu
