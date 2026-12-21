//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Views/Slider/Internal/SliderDataModel.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Feedback/ImpactFeedbackGenerator/ImpactFeedbackGenerator.h"
#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "UiUi/Views/LiquidLens/LiquidLensView.h"
#include <cmath>
#include <memory>
#include <optional>

namespace uiui {
class Slider;
enum class SliderStyle : uint8_t;
} // namespace uiui

namespace uiui::detail {

class SliderGlassVisualElement final : public View, public GestureRecognizerDelegate {
    public:
    static std::shared_ptr<SliderGlassVisualElement> create();

    SliderGlassVisualElement();

    ~SliderGlassVisualElement() override;

    void attach(const std::shared_ptr<Slider> &slider, const std::shared_ptr<SliderDataModel> &data);

    void setValue(float value, bool animated);

    void didSetValues();

    void didUpdateSliderStyle();

    void didSetMinimumTrackTintColor();

    void didSetMaximumTrackTintColor();

    void didSetThumbTintColor();

    void didSetThumbImageForState(ControlState state);

    void didSetMinimumValueImage();

    void didSetMaximumValueImage();

    void setEnabled(bool enabled);

    bool isEnabled() const {
        return enabled_;
    }

    bool isInteractivelyChanging() const {
        return isInteractivelyChanging_;
    }

    bool isAnimatingValue() const {
        return valueSpring_.isAnimating();
    }

    double presentationNormalizedValue() const {
        return valueSpring_.value_;
    }

    double presentationPressScale() const {
        return pressScaleSpring_.value_;
    }

    std::shared_ptr<const Image> currentThumbImage() const;

    std::shared_ptr<View> clipView() const {
        return clipView_;
    }

    std::shared_ptr<View> trackView() const {
        return trackView_;
    }

    std::shared_ptr<View> barView() const {
        return barView_;
    }

    std::shared_ptr<ImageView> minimumView() const {
        return minimumView_;
    }

    std::shared_ptr<ImageView> maximumView() const {
        return maximumView_;
    }

    std::shared_ptr<LiquidLensView> lensView() const {
        return lensView_;
    }

    std::shared_ptr<ImageView> thumbImageView() const {
        return thumbImageView_;
    }

    std::shared_ptr<LongPressGestureRecognizer> expansionGesture() const {
        return expansionGesture_;
    }

    std::shared_ptr<PanGestureRecognizer> panGesture() const {
        return pan_;
    }

    std::shared_ptr<ImpactFeedbackGenerator> impactFeedbackGenerator() const {
        return feedbackGenerator_;
    }

    bool gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) override;

    bool shouldReceiveTouch(const GestureRecognizer &gestureRecognizer, const Touch &touch) override;

    bool
    shouldRecognizeSimultaneously(const GestureRecognizer &first, const GestureRecognizer &second) override;

    protected:
    void layoutSubviews() override;

    void didMoveToWindow() override;

    void tintColorDidChange() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    bool advanceAnimations(double timestamp) override;

    private:
    struct ScalarSpring {
        double value_ = 0.0;
        double velocity_ = 0.0;
        double target_ = 0.0;
        Spring spring_ = Spring::fromResponse(0.4, 0.8);

        bool isAnimating() const {
            return std::abs(value_ - target_) > 1e-5 || std::abs(velocity_) > 1e-4;
        }

        void snap(double next) {
            value_ = next;
            target_ = next;
            velocity_ = 0.0;
        }

        void retarget(double next, double response, double dampingRatio) {
            target_ = next;
            spring_ = Spring::fromResponse(response, dampingRatio);
        }

        bool advance(double dt) {
            if (!isAnimating()) {
                value_ = target_;
                velocity_ = 0.0;
                return false;
            }
            spring_.update(value_, velocity_, target_, dt);
            if (!isAnimating()) {
                value_ = target_;
                velocity_ = 0.0;
                return false;
            }
            return true;
        }
    };

    void initSubviews();

    void updateColorsAndThumbAppearance();

    void updateSubviewOrder();

    void applyPresentationState();

    void handleExpansionGesture();

    void handlePan();

    bool shouldBeginAtLocation(ipr::Point pointInElement, const Slider &slider) const;

    void updateBoundaryFeedback(double clampedNormalizedValue, bool interactive);

    ipr::Size restingThumbSize() const;

    ipr::Size liftedThumbSize() const;

    bool layoutsRightToLeft() const;

    std::weak_ptr<Slider> slider_;
    std::shared_ptr<SliderDataModel> data_;
    std::shared_ptr<View> clipView_;
    std::shared_ptr<View> trackView_;
    std::shared_ptr<View> barView_;
    std::shared_ptr<ImageView> minimumView_;
    std::shared_ptr<ImageView> maximumView_;
    std::shared_ptr<LiquidLensView> lensView_;
    std::shared_ptr<ImageView> thumbImageView_;
    std::shared_ptr<LongPressGestureRecognizer> expansionGesture_;
    std::shared_ptr<PanGestureRecognizer> pan_;
    std::shared_ptr<ImpactFeedbackGenerator> feedbackGenerator_;

    ScalarSpring valueSpring_;
    ScalarSpring pressScaleSpring_;
    std::optional<double> animationTimestamp_;

    double panTarget_ = 0.0;
    double previousPanTranslation_ = 0.0;
    PointerKind lastTouchKind_ = PointerKind::Touch;
    int currentFeedbackRegion_ = 0;
    bool enabled_ = true;
    bool isInteractivelyChanging_ = false;
    bool panActive_ = false;
    bool hasPendingNonContinuousEvent_ = false;
};

} // namespace uiui::detail
