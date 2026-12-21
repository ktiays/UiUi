//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Views/View/Axis.h"

namespace uiui::detail {

class ScrollViewPanGestureRecognizer final : public PanGestureRecognizer {
    public:
    ScrollViewPanGestureRecognizer();

    double eventTimestamp() const;

    // The contact's movement since it went down.
    ipr::Point contactMovement() const {
        return movement();
    }

    // The axis a directional lock keeps; Neither while unlocked.
    Axis lockingAxis() const {
        return lockingAxis_;
    }

    // None while a caught view has not moved the threshold, and none while the active scroll event is
    // discrete.
    ipr::Point velocity() const override;

    std::optional<ipr::Point> velocityInView(const std::shared_ptr<View> &view) const override;

    // The pan's velocity, discrete scrolls included; none while a caught view has not moved the threshold.
    std::optional<ipr::Point> velocityIncludingDiscreteScrollInView(const std::shared_ptr<View> &view) const;

    // The pan's translation scaled by the discrete fast scroll multiplier.
    std::optional<ipr::Point> translationInView(const std::shared_ptr<View> &view) const override;

    void setDiscreteFastScrollMultiplier(double multiplier) {
        discreteFastScrollMultiplier_ = multiplier;
    }

    // The pan's active scroll event (_activeEventOfType: 10), or null.
    std::shared_ptr<const detail::ScrollEvent> activeScrollEvent() const;

    // Whether the pan's first active touch is a pointer touch.
    bool firstActiveTouchIsPointerTouch() const;

    bool caughtDeceleratingScrollView() const {
        return caught_;
    }

    // A scroll event the pan accepts starts the scroll view's tracking unless it tracks already.
    bool shouldReceiveEvent(const Event &event) const override;

    bool shouldReceiveTouch(const Touch &touch, const Event &event) const override;

    // A pan and a scroll-view pan.
    bool isGestureType(GestureType type) const override {
        return type == GestureType::Pan || type == GestureType::ScrollViewPan;
    }

    protected:
    void pointerEvent(const PointerEvent &event) override;

    // A Cancelled phase ends a Began pan that caught a decelerating view before any delivery; then the
    // pan's own handling. In MayBegin or Began from Possible the pan notes whether the scroll is discrete
    // and begins scrolling (_beginScrollWithEvent:); Changed checks a caught view
    // (_handleCaughtDeceleratingScrollViewWithEvent:); Ended and Cancelled end a Began or Changed pan,
    // fail a Possible one ("scrollCancelled") and clear the discrete note.
    void scrollingChangedWithEvent(const detail::ScrollEvent &event) override;

    // None while the scroll view can scrub with the pan's one touch; otherwise the pan's.
    double movementThreshold() const override;

    void reset() override;

    bool shouldTryToBegin(ipr::Point movement) override;

    ipr::Point adjustedMovement(ipr::Point movement, double timestamp) override;

    private:
    // When the scroll view should begin scrolling and track immediately while decelerating, the pan
    // catches it and begins, taking the previous drag's lock; the previous lock is then forgotten. The
    // parent scroll view transfer is not built.
    void beginScrollWithEvent();

    // The translation stays zero until the contact qualifies as it would to begin a drag, then gives up
    // the threshold.
    void handleCaughtDeceleratingScrollViewWithEvent();

    double eventTimestamp_ = 0;
    // _activeEventIsDiscrete.
    bool activeEventIsDiscrete_ = false;
    // _discreteFastScrollMultiplier.
    double discreteFastScrollMultiplier_ = 1;
    // _scrollViewCanScrubWithTouch, noted when the first touch is offered.
    mutable bool scrollViewCanScrubWithTouch_ = false;
    // A contact caught a decelerating view and has not moved the threshold yet.
    bool caught_ = false;
    Axis lockingAxis_ = Axis::Neither;
    // The lock of the previous drag, restored when the next contact catches the moving view.
    Axis lastLockingAxis_ = Axis::Neither;
    std::optional<double> lastSampleTimestamp_;
};

} // namespace uiui::detail
