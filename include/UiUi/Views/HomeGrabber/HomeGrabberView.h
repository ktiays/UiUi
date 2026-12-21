//
//  Created by ktiays on 2026/11/15.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/InputEvents.h"
#include "UiUi/Views/HomeGrabber/LumaDodgePillView.h"
#include "UiUi/Views/View/View.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>

namespace uiui {

class PointerInteraction;
class TapGestureRecognizer;
class Timer;

// SBHomeGrabberView _presence.
enum class HomeGrabberPresence : int {
    Visible = 0,
    Hidden = 2,
};

// Home indicator view hosting an affordance container around LumaDodgePillView with pixel-rounded
// bottom-center placement, live GPU backdrop luminance dodging, auto-hide to alpha 0.0 (removing backdrop
// work while hidden), pointer lift and reveal inside pointerInteractionHitTestRect, tap bounce, and
// bottom-edge pan reveal.
class HomeGrabberView : public View {
    public:
    HomeGrabberView();

    explicit HomeGrabberView(ipr::Rect frame);

    ~HomeGrabberView() override;

    // Container view around pillView whose alpha animates between 1.0 (Visible) and 0.0 (Hidden) and
    // receives the pointer lift effect.
    const std::shared_ptr<View> &homeAffordanceView() const {
        return homeAffordanceView_;
    }

    const std::shared_ptr<LumaDodgePillView> &pillView() const {
        return pillView_;
    }

    HomeGrabberPresence presence() const {
        return presence_;
    }

    // -[SBHomeGrabberView autoHides] / -[SBHomeGrabberView setAutoHides:].
    bool autoHides() const {
        return autoHides_;
    }

    void setAutoHides(bool autoHides);

    // Re-evaluates the scene's prefersHomeIndicatorAutoHidden preference.
    void updateAutoHideState();

    // Fallback luminance bias used only while GPU backdrop luminance is still Unknown.
    LumaDodgePillBackgroundLuminance colorBias() const {
        return colorBias_;
    }

    void setColorBias(LumaDodgePillBackgroundLuminance colorBias);

    // The sole condition that selects LumaDodgePillStyle::Thin.
    bool isEdgeProtectEnabled() const {
        return edgeProtectEnabled_;
    }

    void setEdgeProtectEnabled(bool enabled);

    // Overrides automatic idiom-based LumaDodgePillSettings selection when set; nullopt restores
    // automatic Pad/Phone settings.
    const std::optional<LumaDodgePillSettings> &customSettings() const {
        return customSettings_;
    }

    void setCustomSettings(std::optional<LumaDodgePillSettings> settings);

    // Pixel-rounded bottom-center pill frame in `bounds`.
    ipr::Rect grabberFrameForBounds(ipr::Rect bounds) const;

    // Pill frame outset by hitTestOutsetSides (10 pt) horizontally and hitTestOutsetTop (10 pt) vertically
    // around the pill center.
    ipr::Rect pointerInteractionHitTestRect(ipr::Rect bounds) const;

    // -[SBHomeGrabberView standardHomeAffordanceHitTestRectOutsets] and.
    ipr::Rect interactiveRectForBounds(ipr::Rect bounds) const;

    // Reveals the grabber if hidden (0.5 s linear fade to alpha 1.0) and, when auto-hide is active,
    // restarts the 1.0 s idle timer unless hovered.
    void resetAutoHide();

    // Passively observes scene-level touch contacts (in this view's coordinate space) to match
    // SBHomeAffordanceInteractionManager's non-blocking reveal tap and UIRectEdgeBottom pan without
    // stealing touches from underlying views.
    void observeSceneTouches(const TouchesFrame &frame);

    bool isPointerHovered() const {
        return pointerHovered_;
    }

    bool pointInside(ipr::Point point) const override;

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    protected:
    void layoutSubviews() override;

    void didMoveToWindow() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    private:
    class GestureDelegate;
    class PointerDelegate;

    void ensurePrepared();

    void updateEffectiveSettings();

    // -[SBHomeGrabberView _calculateLumaStyle].
    LumaDodgePillStyle calculateLumaStyle() const;

    // -[SBHomeGrabberView _calculateStyle].
    LumaDodgePillStyle calculateStyle() const;

    // -[SBHomeGrabberView _updatePresence:style:withAnimationSettings:].
    void setPresence(HomeGrabberPresence presence, bool animated);

    bool effectiveAutoHides() const;

    void scheduleAutoHideTimer();

    void cancelAutoHideTimer();

    void autoHideTimerFired();

    void didTapGrabber();

    ipr::Size effectiveReferenceSize(ipr::Size fallbackSize) const;

    std::shared_ptr<View> homeAffordanceView_;
    std::shared_ptr<LumaDodgePillView> pillView_;
    std::optional<LumaDodgePillSettings> customSettings_;
    std::shared_ptr<TapGestureRecognizer> tapRecognizer_;
    std::shared_ptr<GestureDelegate> gestureDelegate_;
    std::shared_ptr<PointerInteraction> pointerInteraction_;
    std::shared_ptr<PointerDelegate> pointerDelegate_;
    std::shared_ptr<Timer> autoHideTimer_;
    std::unordered_map<uint64_t, ipr::Point> bottomEdgeTouchOrigins_;
    HomeGrabberPresence presence_ = HomeGrabberPresence::Visible;
    LumaDodgePillBackgroundLuminance colorBias_ = LumaDodgePillBackgroundLuminance::Unknown;
    uint32_t outstandingVisibilityTransitions_ = 0;
    bool prepared_ = false;
    bool autoHides_ = false;
    bool edgeProtectEnabled_ = false;
    bool pointerHovered_ = false;
};

} // namespace uiui
