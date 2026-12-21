//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include <functional>
#include <memory>

namespace uiui {
class View;
} // namespace uiui

namespace uiui::detail::contextMenu {

struct PanVisualState {
    ipr::Point platterOffset;
    double platterScaleMultiplier = 1.0;
    double menuCollapseProgress = 0.0;
    bool dragging = false;
};

class ContextMenuPanControllerDelegate {
    public:
    virtual ~ContextMenuPanControllerDelegate() = default;

    virtual bool panControllerShouldBeginAtLocation(ipr::Point locationInContainer, bool allowSwipeDown) = 0;

    virtual double panControllerRestingPlatterHeight() const = 0;

    virtual void panControllerDidUpdate() = 0;

    virtual void panControllerDidRequestDismiss(double verticalVelocity) = 0;
};

// _UIContextMenuPanController: manages interactive dragging of a rich context menu preview and menu
// platter with rubberbanding, up-drag shrinking toward 198pt, down-drag shrinking and menu collapse past
// the 50pt tear-off threshold, swipe-down dismissal with velocity handoff, and simultaneous cooperation
// with long-press action scrubbing.
class ContextMenuPanController final : public GestureRecognizerDelegate,
                                       public std::enable_shared_from_this<ContextMenuPanController> {
    public:
    static constexpr double rubberbandingCoefficient = 0.2;
    static constexpr double swipeDownTearOffThreshold = 50.0;
    static constexpr double scrubbingRubberbandThreshold = 15.0;
    static constexpr double upDragTargetHeight = 198.0;
    static constexpr double downDragDismissDistance = 250.0;
    static constexpr double fastDismissVelocity = 2000.0;
    static constexpr double swipeDismissVelocity = 300.0;
    static constexpr double maxDismissHandoffVelocity = 4500.0;

    static std::shared_ptr<ContextMenuPanController>
    create(const std::shared_ptr<View> &containerView, ContextMenuPanControllerDelegate *delegate);

    ~ContextMenuPanController() override;

    void setEnabled(bool enabled);

    void setWaitingForInitialTouchEnd(bool waiting);

    bool canSwipeDownToDismiss() const {
        return !waitingForInitialTouchEnd_;
    }

    const std::shared_ptr<PanGestureRecognizer> &panGestureRecognizer() const {
        return pan_;
    }

    PanVisualState visualState() const;

    // Advances the tracking / detent-return springs; returns true while still animating.
    bool advance(double delta);

    // Disables further dragging and returns pan offsets toward zero while keeping menu collapsed if it was.
    void prepareForDismissal();

    void detach();

    // Pure physics helpers (shared between runtime and unit tests).
    static ipr::Point rubberBandedTranslation(ipr::Point rawTranslation, bool canSwipeDown);

    static double platterScaleMultiplierForTranslation(ipr::Point rubberBanded, double restingPlatterHeight);

    static bool shouldDismissForRelease(ipr::Point rawTranslation, ipr::Point velocity, bool canSwipeDown);

    bool shouldRecognizeSimultaneously(
        const GestureRecognizer &recognizer, const GestureRecognizer &other
    ) override;

    private:
    struct Channel {
        double value = 0;
        double velocity = 0;
        double target = 0;

        bool advance(const Spring &spring, double delta, double tolerance = 0.001);
    };

    ContextMenuPanController(ContextMenuPanControllerDelegate *delegate);

    void attachToView(const std::shared_ptr<View> &containerView);

    void handlePan();

    void returnToDetent();

    ContextMenuPanControllerDelegate *delegate_ = nullptr;
    std::weak_ptr<View> containerView_;
    std::shared_ptr<PanGestureRecognizer> pan_;
    bool enabled_ = true;
    bool waitingForInitialTouchEnd_ = false;
    bool dragging_ = false;
    bool dismissing_ = false;

    Channel offsetX_{0, 0, 0};
    Channel offsetY_{0, 0, 0};
    Channel scaleMultiplier_{1.0, 0, 1.0};
    Channel menuCollapse_{0, 0, 0};
};

} // namespace uiui::detail::contextMenu
