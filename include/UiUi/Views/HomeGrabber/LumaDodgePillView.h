//
//  Created by ktiays on 2026/11/15.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/BackdropLayer.h"
#include "Scene/ImageContent.h"
#include "UiUi/Animation/ViewAnimation/ViewAnimation.h"
#include "UiUi/Views/HomeGrabber/LumaDodgePillSettings.h"
#include "UiUi/Views/View/View.h"
#include <functional>
#include <memory>
#include <optional>

namespace uiui {

// MTLumaDodgePillView: the luminance-dodging pill view that renders the iOS and iPadOS Home Indicator
// through a continuous-corner backdrop layer with homeAffordanceBase, gaussianBlur, colorBrightness, and
// colorSaturate filters and live GPU backdrop luminance tracking.
class LumaDodgePillView : public View {
    public:
    explicit LumaDodgePillView(LumaDodgePillSettings settings = {});

    LumaDodgePillView(ipr::Rect frame, LumaDodgePillSettings settings, ipr::Size referenceBounds = {});

    ~LumaDodgePillView() override;

    // -[MTLumaDodgePillView style] / -[MTLumaDodgePillView setStyle:].
    LumaDodgePillStyle style() const {
        return style_;
    }

    void setStyle(LumaDodgePillStyle style);

    // Transitions the backdrop layer's filter parameters in-process over `duration` seconds using `curve`.
    void setStyle(LumaDodgePillStyle style, double duration, AnimationCurve curve = AnimationCurve::Linear);

    // -[MTLumaDodgePillView backgroundLuminance].
    LumaDodgePillBackgroundLuminance backgroundLuminance() const {
        return backgroundLuminance_;
    }

    // -[MTLumaDodgePillView backgroundLuminanceBias] / -[MTLumaDodgePillView setBackgroundLuminanceBias:].
    LumaDodgePillBackgroundLuminance backgroundLuminanceBias() const {
        return backgroundLuminanceBias_;
    }

    void setBackgroundLuminanceBias(LumaDodgePillBackgroundLuminance bias);

    const LumaDodgePillSettings &settings() const {
        return settings_;
    }

    void setSettings(const LumaDodgePillSettings &settings);

    ipr::Size referenceBounds() const {
        return referenceBounds_;
    }

    void setReferenceBounds(ipr::Size referenceBounds);

    // -[MTLumaDodgePillView resetBackgroundLuminanceHysteresis].
    void resetBackgroundLuminanceHysteresis();

    // Evaluates the [darkLumaThreshold, brightLumaThreshold] hysteresis band ([0.37, 0.70]) and notifies
    // the observer when backgroundLuminance changes.
    void updateBackgroundLuminance(double luminance);

    // -[MTLumaDodgePillView setBackgroundLuminanceObserver:].
    void setBackgroundLuminanceChangedHandler(std::function<void(LumaDodgePillView &)> handler);

    // +[MTLumaDodgePillView suggestedSizeForContentWidth:withSettings:] and.
    ipr::Size suggestedSizeForContentWidth(double contentWidth) const;

    // -[MTLumaDodgePillView suggestedEdgeSpacing].
    double suggestedEdgeSpacing() const {
        return settings_.edgeSpacing;
    }

    // -[MTLumaDodgePillView sizeThatFits:].
    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    // Plays two additive physical spring impulses (mass 1, stiffness 300, damping 13) of -2 pt and +2 pt
    // separated by 0.2 s on the backdrop layer without mutating the view's model geometry.
    void bounce();

    double presentedBounceOffsetY() const {
        return bounceOffsetY_;
    }

    const LumaDodgePillStyleSettings &presentedStyleSettings() const {
        return presentedStyle_;
    }

    const std::shared_ptr<ipr::BackdropLayer> &backdropLayer() const {
        return backdropLayer_;
    }

    static std::shared_ptr<const ipr::ImageSource> lumaDodgePillMapImageSource();

    protected:
    void layoutSubviews() override;

    bool advanceAnimations(double timestamp) override;

    private:
    struct StyleAnimation {
        LumaDodgePillStyleSettings fromStyle;
        LumaDodgePillStyleSettings toStyle;
        double fromOpacity = 0.0;
        double toOpacity = 0.0;
        double duration = 0.0;
        AnimationCurve curve = AnimationCurve::Linear;
        std::optional<double> startTimestamp;
    };

    void initializeBackdrop();

    void updateLumaTracking();

    void applyPresentedStyle();

    void updateBackdropGeometry();

    std::optional<double> currentDispatcherTimestamp() const;

    LumaDodgePillSettings settings_;
    ipr::Size referenceBounds_;
    LumaDodgePillStyle style_ = LumaDodgePillStyle::None;
    LumaDodgePillBackgroundLuminance backgroundLuminance_ = LumaDodgePillBackgroundLuminance::Unknown;
    LumaDodgePillBackgroundLuminance backgroundLuminanceBias_ = LumaDodgePillBackgroundLuminance::Unknown;
    double lastLuminance_ = 0.0;
    bool hasLastLuminance_ = false;
    LumaDodgePillStyleSettings presentedStyle_;
    double presentedOpacity_ = 0.0;
    std::optional<StyleAnimation> styleAnimation_;
    std::optional<double> bounceStartTimestamp_;
    double bounceOffsetY_ = 0.0;
    std::function<void(LumaDodgePillView &)> backgroundLuminanceChangedHandler_;

    std::shared_ptr<ipr::BackdropLayer> backdropLayer_;
    struct Filters;
    std::unique_ptr<Filters> filters_;
};

} // namespace uiui
