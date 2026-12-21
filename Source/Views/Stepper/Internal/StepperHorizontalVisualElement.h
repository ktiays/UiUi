//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Views/Button/Button.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include <map>
#include <memory>
#include <optional>
#include <utility>

namespace uiui {
class Stepper;
} // namespace uiui

namespace uiui::detail {

// Shifts the segment content rect toward the outer rounded cap and centers the glyph rounded to the
// display scale.
class StepperButton final : public Button {
    public:
    StepperButton();

    bool isLeft() const {
        return left_;
    }

    void setLeft(bool left);

    ipr::Rect imageRectForContentRect(ipr::Rect contentRect) const override;

    private:
    bool left_ = false;
};

// UIStepperHorizontalVisualElement: owns the stepper's segment backgrounds, center divider, press
// highlights, plus/minus glyph buttons, touch tracking, and three-tier autorepeat timer.
class StepperHorizontalVisualElement final : public View {
    public:
    static std::shared_ptr<StepperHorizontalVisualElement> create();

    StepperHorizontalVisualElement();

    ~StepperHorizontalVisualElement() override;

    static constexpr ipr::Size initialSize() {
        return {94.0, 32.0};
    }

    void setStepperControl(const std::shared_ptr<Stepper> &stepper) {
        stepperControl_ = stepper;
    }

    double value() const {
        return value_;
    }

    void setValue(double value);

    double minimumValue() const {
        return minimumValue_;
    }

    void setMinimumValue(double minimumValue);

    double maximumValue() const {
        return maximumValue_;
    }

    void setMaximumValue(double maximumValue);

    double stepValue() const {
        return stepValue_;
    }

    void setStepValue(double stepValue);

    bool isContinuous() const {
        return continuous_;
    }

    void setContinuous(bool continuous) {
        continuous_ = continuous;
    }

    bool autorepeat() const {
        return autorepeat_;
    }

    void setAutorepeat(bool autorepeat);

    bool wraps() const {
        return wraps_;
    }

    void setWraps(bool wraps);

    void setEnabled(bool enabled);

    bool isEnabled() const {
        return enabled_;
    }

    void setBackgroundImage(std::shared_ptr<const Image> image, ControlState state);

    std::shared_ptr<const Image> backgroundImage(ControlState state) const;

    void setDividerImage(std::shared_ptr<const Image> image, ControlState leftState, ControlState rightState);

    std::shared_ptr<const Image> dividerImage(ControlState leftState, ControlState rightState) const;

    void setIncrementImage(std::shared_ptr<const Image> image, ControlState state);

    std::shared_ptr<const Image> incrementImage(ControlState state) const;

    void setDecrementImage(std::shared_ptr<const Image> image, ControlState state);

    std::shared_ptr<const Image> decrementImage(ControlState state) const;

    ipr::Size sizeThatFitsForControl(ipr::Size availableSize) const;

    bool pointMostlyInside(ipr::Point point, const Event *event) const;

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    bool beginTracking(const std::shared_ptr<Touch> &touch, const Event &event);

    bool continueTracking(const std::shared_ptr<Touch> &touch, const Event &event);

    void endTracking(const std::shared_ptr<Touch> &touch, const Event &event);

    void cancelTracking(const Event *event);

    void stopTimer();

    void didMoveFromWindow(
        const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
    ) override;

    const std::shared_ptr<StepperButton> &minusButton() const {
        return minusButton_;
    }

    const std::shared_ptr<StepperButton> &plusButton() const {
        return plusButton_;
    }

    const std::shared_ptr<ImageView> &leftBackground() const {
        return leftBackground_;
    }

    const std::shared_ptr<ImageView> &rightBackground() const {
        return rightBackground_;
    }

    const std::shared_ptr<ImageView> &middleView() const {
        return middleView_;
    }

    const std::shared_ptr<View> &dividerPillView() const {
        return dividerPillView_;
    }

    const std::shared_ptr<View> &leftHighlight() const {
        return leftHighlight_;
    }

    const std::shared_ptr<View> &rightHighlight() const {
        return rightHighlight_;
    }

    bool hasActiveTimer() const {
        return repeatTimer_ != nullptr && repeatTimer_->isValid();
    }

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    bool advanceAnimations(double timestamp) override;

    private:
    struct HighlightAnimationState {
        bool highlighted = false;
        bool animating = false;
        double alpha = 0.0;
        double alphaVelocity = 0.0;
        double insetProgress = 1.0;
        double insetVelocity = 0.0;
        double releaseDelay = 0.0;
    };

    void commonStepperInit();

    void updateButtonEnabled();

    ipr::Rect leftHighlightFrame() const;

    ipr::Rect leftHighlightInsetFrame() const;

    ipr::Rect rightHighlightFrame() const;

    ipr::Rect rightHighlightInsetFrame() const;

    void updateHighlight(
        View &highlightView, HighlightAnimationState &state, const StepperButton &button, bool onRight
    );

    void applyHighlightPresentation(View &highlightView, const HighlightAnimationState &state, bool onRight);

    void syncDividerPillAlpha();

    void updateElementAlphaAndCornerRadius();

    void applyDefaultSymbolImages(StepperButton &button, const char *symbolName);

    bool advanceHighlightState(HighlightAnimationState &state, double dt);

    void updateBackgroundForButtonState();

    void updateDividerImageForButtonState();

    void startTimer();

    void scheduleTimer(double delay);

    void updateCount();

    void applyStep(bool incrementing);

    double dividerWidth() const;

    const std::shared_ptr<StepperButton> &leftOrderedButton() const;

    const std::shared_ptr<StepperButton> &rightOrderedButton() const;

    std::shared_ptr<StepperButton> buttonAtPoint(ipr::Point point) const;

    ControlState segmentStateForButton(const StepperButton &button) const;

    bool hasCustomBackgroundImages() const {
        return !backgroundImages_.empty();
    }

    bool hasCustomImages() const {
        return !backgroundImages_.empty() || !dividerImages_.empty() || !customIncrementImages_.empty() ||
               !customDecrementImages_.empty();
    }

    using DividerKey = std::pair<uint64_t, uint64_t>;

    std::weak_ptr<Stepper> stepperControl_;
    std::shared_ptr<ImageView> leftBackground_;
    std::shared_ptr<ImageView> rightBackground_;
    std::shared_ptr<ImageView> middleView_;
    std::shared_ptr<View> dividerPillView_;
    std::shared_ptr<View> leftHighlight_;
    std::shared_ptr<View> rightHighlight_;
    std::shared_ptr<StepperButton> minusButton_;
    std::shared_ptr<StepperButton> plusButton_;
    std::shared_ptr<Timer> repeatTimer_;
    HighlightAnimationState leftHighlightState_;
    HighlightAnimationState rightHighlightState_;
    std::optional<double> animationTimestamp_;
    double value_ = 0.0;
    double minimumValue_ = 0.0;
    double maximumValue_ = 100.0;
    double stepValue_ = 1.0;
    int repeatCount_ = 0;
    bool didStepDuringTracking_ = false;
    bool continuous_ = true;
    bool autorepeat_ = true;
    bool wraps_ = false;
    bool enabled_ = true;
    std::map<uint64_t, std::shared_ptr<const Image>> backgroundImages_;
    std::map<DividerKey, std::shared_ptr<const Image>> dividerImages_;
    std::map<uint64_t, std::shared_ptr<const Image>> customIncrementImages_;
    std::map<uint64_t, std::shared_ptr<const Image>> customDecrementImages_;
};

} // namespace uiui::detail
