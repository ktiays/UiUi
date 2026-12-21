//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Feedback/ImpactFeedbackGenerator/ImpactFeedbackGenerator.h"
#include "UiUi/Gestures/LongPressGestureRecognizer/LongPressGestureRecognizer.h"
#include "UiUi/Gestures/PanGestureRecognizer/PanGestureRecognizer.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "UiUi/Views/LiquidLens/LiquidLensView.h"
#include "Source/Views/Switch/Internal/SwitchMVEGestureTrackingSession.h"
#include <optional>

namespace uiui {
class Switch;
}

namespace uiui::detail {

// UISwitchModernVisualElement: the view inside a switch that draws the well and the knob and
// recognizes the switch's gestures. It reports value changes and touch-up-inside to its switch
// control; it never tracks touches as a control. Uses the Liquid Glass presentation.
class SwitchModernVisualElement final : public View, public GestureRecognizerDelegate {
    public:
    static std::shared_ptr<SwitchModernVisualElement> create();

    SwitchModernVisualElement();

    void setOnTintColor(std::optional<Color> color);

    void setSwitchControl(const std::shared_ptr<Switch> &control) {
        switchControl_ = control;
    }

    std::shared_ptr<LiquidLensView> knobView() const {
        return knobView_;
    }

    std::shared_ptr<View> switchWellView() const {
        return switchWellView_;
    }

    std::shared_ptr<View> switchWellContainerView() const {
        return switchWellContainerView_;
    }

    std::shared_ptr<ImageView> switchWellImageView() const {
        return switchWellImageView_;
    }

    std::shared_ptr<LongPressGestureRecognizer> longPress() const {
        return longPress_;
    }

    std::shared_ptr<PanGestureRecognizer> pan() const {
        return pan_;
    }

    const SwitchMVEGestureTrackingSession &gestureTrackingSession() const {
        return *gestureTrackingSession_;
    }

    bool on() const {
        return on_;
    }

    bool displayedOn() const {
        return on_;
    }

    bool pressed() const {
        return pressed_;
    }

    void setPressed(bool pressed) {
        pressed_ = pressed;
    }

    void setOn(bool on, bool animated);

    // Alpha 1 or 0.5, and user interaction.
    void setEnabled(bool enabled);

    bool isEnabled() const {
        return enabled_;
    }

    // A changed attribute rebuilds the well and the knob for the new direction.
    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    void interactiveChangeToDisplayedOn(bool on);

    void sendStateChangeActions();

    std::shared_ptr<ImpactFeedbackGenerator> impactFeedbackGenerator() const {
        return impactFeedbackGenerator_;
    }

    // The knob's presented horizontal center in the element's coordinates.
    double knobPosition() const {
        return knobPosition_;
    }

    // The gradient's center in the element's coordinates: the running "SwitchWellPosition" animation's
    // presented position, else the model position.
    ipr::Point wellImagePresentedPosition() const;

    bool gestureRecognizerShouldBegin(const GestureRecognizer &) override {
        return true;
    }

    bool shouldReceiveEvent(const GestureRecognizer &gestureRecognizer, const Event &event) override;

    bool
    shouldRecognizeSimultaneously(const GestureRecognizer &first, const GestureRecognizer &second) override;

    bool shouldRequireFailureOf(
        const GestureRecognizer &gestureRecognizer, const GestureRecognizer &other
    ) override;

    protected:
    void didMoveToWindow() override;

    bool advanceAnimations(double timestamp) override;

    private:
    // A running "SwitchWellPosition" CASpringAnimation on the gradient's position.
    struct WellPositionAnimation {
        double toValue;
        double position;
        double velocity;
        double elapsed;
        double mass;
        double stiffness;
        double damping;
        double duration;
    };

    void initWithFrame();

    void invalidateControl();

    void invalidateWell();

    void invalidateKnob();

    void orderSubviews();

    void switchToStaticMode(bool isStatic);

    void animationDidStop(bool finished);

    void handleLongPress();

    void handleLongPressWithGestureLocationInBounds(ipr::Point location, GestureState state);

    void handlePan();

    void handlePanWithGestureLocationInBounds(
        ipr::Point location,
        double horizontalTranslation,
        GestureState state,
        const std::function<void()> &resetPanTranslation
    );

    void updateDisplayAnimated(bool animated);

    void updateDisplayWithAnimationIfNeeded();

    void transitionKnobToPressed(bool pressed, bool on, bool animated);

    void transitionKnobToOn(bool on, bool animated);

    void transitionKnobToPressed(bool pressed, bool animated);

    void transitionWellViewToPressed(bool pressed, bool on, bool animated);

    // The knob's horizontal center, for the knob bounds of the pressed state.
    double knobPositionAdjusted(bool adjusted, bool on, double offset, bool pressed) const;

    double knobPositionOn(bool on, bool pressed) const;

    // The gradient's center for the value, for the gradient's bounds.
    ipr::Point wellPositionOn(bool on) const;

    std::shared_ptr<const Image> effectiveGradientImage() const;

    Color effectiveTintColor() const;

    Color effectiveOnTintColor() const;

    void updateAppearance();

    void performStateChangeFeedback();

    std::weak_ptr<Switch> switchControl_;
    std::shared_ptr<View> switchWellView_;
    std::shared_ptr<View> switchWellContainerView_;
    std::shared_ptr<ImageView> switchWellImageView_;
    std::shared_ptr<LiquidLensView> knobView_;
    std::shared_ptr<LongPressGestureRecognizer> longPress_;
    std::shared_ptr<PanGestureRecognizer> pan_;
    std::unique_ptr<SwitchMVEGestureTrackingSession> gestureTrackingSession_;
    std::shared_ptr<ImpactFeedbackGenerator> impactFeedbackGenerator_;
    bool on_ = false;
    std::optional<Color> onTintColor_;
    bool pressed_ = false;
    bool startedOn_ = false;
    bool enabled_ = true;
    // The pan translation at the last value change (_zeroOffset).
    double zeroOffset_ = 0;
    double knobPosition_ = 0;
    double knobPositionTarget_ = 0;
    double knobVelocity_ = 0;
    // The gradient's model position and its running position animation.
    ipr::Point wellImagePosition_;
    std::optional<WellPositionAnimation> wellPositionAnimation_;
    std::optional<double> timestamp_;
};

} // namespace uiui::detail
