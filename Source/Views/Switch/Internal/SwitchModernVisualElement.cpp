//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/Switch/Internal/SwitchModernVisualElement.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "Source/Traits/Internal/FallbackEnvironment.h"
#include "Source/Views/ScrollView/Internal/ScrollViewDelayedTouchesBeganGestureRecognizer.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Resources/ResourceBundle.h"
#include "UiUi/Views/Switch/Switch.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail {
namespace {
constexpr ipr::Size preferredContentSize{63, 28};
constexpr double longPressMinimumDuration = 0.01;
constexpr double knobMinimumPosition = 20.5;
constexpr double knobMaximumPosition = 42.5;
constexpr double knobCenterY = 14;
constexpr ipr::Size knobRestingSize{37, 24};
constexpr ipr::Size knobPressedSize{58, 115.0 / 3};
constexpr double wellImageHeight = 31;
constexpr double wellCornerRadius = 14;
// The gradient's vertical center.
constexpr double wellImageCenterY = 15.5;

Spring wellSpring(bool towardOn) {
    return Spring::fromResponse(towardOn ? 0.68 : 0.4, 1.0);
}

// Feedback is on, without delay, at full intensity.
constexpr bool feedbackEnabled = true;
constexpr double impactIntensity = 1.0;

// UIRoundToViewScale.
double roundToScale(double value, double scale) {
    return scale > 0 ? std::round(value * scale) / scale : value;
}
} // namespace

std::shared_ptr<SwitchModernVisualElement> SwitchModernVisualElement::create() {
    auto element = std::make_shared<SwitchModernVisualElement>();
    element->setFrame({0, 0, preferredContentSize.width, preferredContentSize.height});
    element->initWithFrame();
    return element;
}

SwitchModernVisualElement::SwitchModernVisualElement() {
    layer()->setName("SwitchVisualElement");
}

Color SwitchModernVisualElement::effectiveTintColor() const {
    return Color::tertiaryLabel();
}

Color SwitchModernVisualElement::effectiveOnTintColor() const {
    return onTintColor_.value_or(Color::systemGreen());
}

void SwitchModernVisualElement::setOnTintColor(std::optional<Color> color) {
    if (onTintColor_ != color) {
        onTintColor_ = std::move(color);
        if (switchWellImageView_) {
            switchWellImageView_->setImage(effectiveGradientImage());
        }
    }
    updateDisplayWithAnimationIfNeeded();
}

void SwitchModernVisualElement::updateDisplayWithAnimationIfNeeded() {
    updateDisplayAnimated(ViewAnimationState::currentAnimationDuration() > 0);
}

void SwitchModernVisualElement::initWithFrame() {
    invalidateControl();
    setPressed(false);
    const auto delegate = std::dynamic_pointer_cast<GestureRecognizerDelegate>(shared_from_this());
    const std::weak_ptr<SwitchModernVisualElement> weakSelf =
        std::static_pointer_cast<SwitchModernVisualElement>(shared_from_this());
    // UISwitch-longPress. UIKit also calls _setCanExcludeWithActiveRequirements:NO: while a failure
    // requirement is unresolved the recognizer excludes nothing. A UiUi recognizer waiting for a
    // requirement has not recognized and excludes nothing either.
    longPress_ = std::make_shared<LongPressGestureRecognizer>(longPressMinimumDuration);
    longPress_->addTarget(weakSelf.lock(), &SwitchModernVisualElement::handleLongPress);
    addGestureRecognizer(longPress_);
    longPress_->setDelegate(delegate);
    // UISwitch-pan, with _setHysteresis:0 and _setCanExcludeWithActiveRequirements:NO.
    pan_ = std::make_shared<PanGestureRecognizer>();
    pan_->setHysteresis(0);
    pan_->addTarget(weakSelf.lock(), &SwitchModernVisualElement::handlePan);
    addGestureRecognizer(pan_);
    pan_->setDelegate(delegate);
    // UIKit makes the light impact configuration, tweaked for UISwitch's "valueChange" usage, and binds
    // the generator to the element.
    impactFeedbackGenerator_ =
        ImpactFeedbackGenerator::create(ImpactFeedbackStyle::Light, shared_from_this());
    // The session latches the element's layout direction at creation time and keeps it for its lifetime.
    gestureTrackingSession_ = std::make_unique<SwitchMVEGestureTrackingSession>(*this);
}

void SwitchModernVisualElement::invalidateControl() {
    // UIKit also makes the element's traits the current trait collection; UiUi views resolve their
    // colors with their own traits.
    const FallbackEnvironmentScope environment(this);
    invalidateWell();
    invalidateKnob();
    // -_invalidateOnOffImages: the on/off labels are not modeled.
}

void SwitchModernVisualElement::invalidateWell() {
    if (switchWellView_) {
        switchWellView_->removeFromSuperview();
        switchWellImageView_->removeFromSuperview();
        switchWellContainerView_->removeFromSuperview();
    }
    const auto gradient = effectiveGradientImage();
    switchWellImageView_ = std::make_shared<ImageView>(gradient);
    switchWellImageView_->layer()->setName("SwitchWellGradient");
    switchWellImageView_->setFrame({0, 0, gradient ? gradient->size().width : 0, wellImageHeight});
    switchWellImageView_->setHidden(true);
    wellImagePosition_ = switchWellImageView_->center();
    wellPositionAnimation_.reset();
    switchWellContainerView_ = std::make_shared<View>();
    switchWellContainerView_->setUserInteractionEnabled(false);
    switchWellContainerView_->layer()->setName("SwitchWellContainer");
    switchWellContainerView_->setFrame(bounds());
    switchWellContainerView_->layer()->setCornerRadius(wellCornerRadius);
    switchWellContainerView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    switchWellContainerView_->setClipsToBounds(false);
    switchWellContainerView_->addSubview(switchWellImageView_);
    switchWellView_ = std::make_shared<View>();
    switchWellView_->setUserInteractionEnabled(false);
    switchWellView_->layer()->setName("SwitchWell");
    switchWellView_->setFrame(bounds());
    switchWellView_->setBackgroundColor(effectiveTintColor());
    switchWellView_->layer()->setCornerRadius(wellCornerRadius);
    switchWellView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    orderSubviews();
    transitionWellViewToPressed(false, on_, false);
    transitionKnobToPressed(pressed_, on_, false);
}

void SwitchModernVisualElement::invalidateKnob() {
    if (!knobView_) {
        knobView_ = std::make_shared<LiquidLensView>();
        knobView_->setUserInteractionEnabled(false);
        // Use an opaque white resting background across both light and dark appearances.
        knobView_->setRestingBackgroundColor(Color::white());
    }
    transitionKnobToPressed(false, false);
    transitionKnobToOn(on_, false);
    // UIKit's lens takes its center and bounds from the knob transitions; UiUi's lens covers the
    // element and draws its lens at the knob position.
    knobView_->setFrame(bounds());
    addSubview(knobView_);
    orderSubviews();
    updateAppearance();
}

void SwitchModernVisualElement::orderSubviews() {
    // The well at index 0 and its container above it.
    insertSubview(switchWellView_, 0);
    const auto &children = subviews();
    const auto well = std::find(children.begin(), children.end(), switchWellView_);
    insertSubview(switchWellContainerView_, static_cast<size_t>(std::distance(children.begin(), well)) + 1);
}

void SwitchModernVisualElement::switchToStaticMode(bool isStatic) {
    switchWellContainerView_->setClipsToBounds(!isStatic);
    switchWellImageView_->setHidden(isStatic);
    // The well is initialized before UIKit creates its knob.
    if (knobView_) {
        knobView_->setTintColor(on_ ? effectiveOnTintColor() : effectiveTintColor());
    }
    switchWellContainerView_->setBackgroundColor(isStatic && on_ ? effectiveOnTintColor() : Color::clear());
}

void SwitchModernVisualElement::animationDidStop(bool finished) {
    if (finished) {
        switchToStaticMode(true);
    }
}

void SwitchModernVisualElement::setOn(bool on, bool animated) {
    gestureTrackingSession_->setDisplayedOnValue(on);
    on_ = on;
    updateDisplayAnimated(animated);
}

void SwitchModernVisualElement::setEnabled(bool enabled) {
    setAlpha(enabled ? 1 : 0.5);
    enabled_ = enabled;
    setUserInteractionEnabled(enabled);
}

void SwitchModernVisualElement::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    const auto previous = semanticContentAttribute();
    View::setSemanticContentAttribute(attribute);
    if (previous != semanticContentAttribute()) {
        invalidateControl();
    }
}

void SwitchModernVisualElement::interactiveChangeToDisplayedOn(bool on) {
    if (on != on_) {
        setOn(on, true);
        performStateChangeFeedback();
    }
}

void SwitchModernVisualElement::performStateChangeFeedback() {
    if (!feedbackEnabled) {
        return;
    }
    // UIKit plays inside -performFeedbackWithDelay:insideBlock: with the settings' haptic delay, which is
    // zero, so the impact plays at once. The location is the element's center, in its superview's
    // coordinates, which UIKit passes as is.
    impactFeedbackGenerator_->impactOccurred(impactIntensity, center());
}

void SwitchModernVisualElement::sendStateChangeActions() {
    if (const auto control = switchControl_.lock()) {
        control->visualElement(*this, on_);
    }
}

bool SwitchModernVisualElement::shouldReceiveEvent(
    const GestureRecognizer &gestureRecognizer, const Event &event
) {
    if (&gestureRecognizer == longPress_.get()) {
        const auto &touches = event.allTouches();
        const bool pointer = touches.size() == 1 && touches.front()->type() == PointerKind::Mouse;
        longPress_->setMinimumPressDuration(pointer ? 0 : longPressMinimumDuration);
    }
    return true;
}

bool SwitchModernVisualElement::shouldRecognizeSimultaneously(
    const GestureRecognizer &first, const GestureRecognizer &second
) {
    return (&first == longPress_.get() && &second == pan_.get()) ||
           (&first == pan_.get() && &second == longPress_.get());
}

bool SwitchModernVisualElement::shouldRequireFailureOf(
    const GestureRecognizer &gestureRecognizer, const GestureRecognizer &other
) {
    if (&gestureRecognizer != longPress_.get() && &gestureRecognizer != pan_.get()) {
        return false;
    }
    return dynamic_cast<const ScrollViewDelayedTouchesBeganGestureRecognizer *>(&other) != nullptr;
}

void SwitchModernVisualElement::handleLongPress() {
    const auto location = longPress_->locationInView(shared_from_this()).value_or(ipr::Point{});
    handleLongPressWithGestureLocationInBounds(location, longPress_->state());
}

void SwitchModernVisualElement::handleLongPressWithGestureLocationInBounds(ipr::Point, GestureState state) {
    auto &session = *gestureTrackingSession_;
    // The press remains active even when the touch leaves the control.
    const bool wasOn = on();
    const bool wasPressed = pressed();
    bool applyAndSendActions = false;
    bool touchUpInside = false;
    setPressed(true);
    switch (state) {
        case GestureState::Began:
            startedOn_ = wasOn;
            session.reset();
            impactFeedbackGenerator_->activate();
            session.setPendingDisplayedOnValue(!on(), longPress_.get());
            break;
        case GestureState::Ended:
            if (session.canApplyPendingOnValueForGesture(longPress_.get())) {
                session.applyPendingDisplayedOnValueWithoutSendingActions();
                touchUpInside = true;
                applyAndSendActions = true;
            }
            break;
        case GestureState::Changed:
            if (session.canApplyPendingOnValueForGesture(pan_.get())) {
                session.applyPendingDisplayedOnValueWithoutSendingActions();
            } else {
                transitionKnobToPressed(pressed_, on_, true);
            }
            break;
        default:
            break;
    }
    const bool ended = SwitchMVEGestureTrackingSession::gestureIsInEndState(state);
    if (ended) {
        setPressed(false);
        session.applyPendingDisplayedOnValueWithoutSendingActions();
        if (impactFeedbackGenerator_->isActive()) {
            impactFeedbackGenerator_->deactivate();
        }
        applyAndSendActions = true;
    }
    if (wasOn != on() || wasPressed != pressed()) {
        updateDisplayAnimated(true);
    }
    // UIKit runs the rest after the Core Animation transaction commits. UiUi has no transaction; the long
    // press's handler is the last to change the session in this event before it runs, because the pan's
    // end only invalidates the pending value, which has already been applied.
    if (applyAndSendActions) {
        session.applyPendingDisplayedOnValueAndSendActions();
    }
    if (ended) {
        if (touchUpInside) {
            if (const auto control = switchControl_.lock()) {
                control->visualElementHadTouchUpInside(*this);
            }
        }
        session.reset();
    }
}

void SwitchModernVisualElement::handlePan() {
    const auto self = shared_from_this();
    const double translation = pan_->translationInView(self).value_or(ipr::Point{}).x - zeroOffset_;
    const auto location = pan_->locationInView(self).value_or(ipr::Point{});
    handlePanWithGestureLocationInBounds(location, translation, pan_->state(), [this] {
        zeroOffset_ = pan_->translationInView(shared_from_this()).value_or(ipr::Point{}).x;
    });
}

void SwitchModernVisualElement::handlePanWithGestureLocationInBounds(
    ipr::Point,
    double horizontalTranslation,
    GestureState state,
    const std::function<void()> &resetPanTranslation
) {
    auto &session = *gestureTrackingSession_;
    if (state == GestureState::Changed) {
        if (session.updatePendingDisplayedOnValueIfMovementIsEnoughToInitiateChange(
                horizontalTranslation, pan_.get()
            )) {
            resetPanTranslation();
        }
    } else if (SwitchMVEGestureTrackingSession::gestureIsInEndState(state)) {
        session.invalidatePendingOnValue();
        zeroOffset_ = 0;
    }
}

void SwitchModernVisualElement::updateDisplayAnimated(bool animated) {
    // Animations need presentation layers, which an element outside a window does not have.
    animated = animated && window();
    transitionKnobToOn(on_, animated);
    transitionKnobToPressed(pressed_, animated);
    transitionWellViewToPressed(pressed_, on_, animated);
}

void SwitchModernVisualElement::transitionKnobToOn(bool on, bool animated) {
    transitionKnobToPressed(pressed_, on, animated);
}

void SwitchModernVisualElement::transitionKnobToPressed(bool pressed, bool animated) {
    transitionKnobToPressed(pressed, on_, animated);
}

void SwitchModernVisualElement::transitionKnobToPressed(bool pressed, bool on, bool animated) {
    // _invalidateWell transitions the knob before _invalidateKnob creates it; UIKit messages nil.
    if (!knobView_) {
        return;
    }
    // A pressed knob follows the pan from the side it started on; a released one rests on its value's side.
    knobPositionTarget_ =
        pressed ? knobPositionAdjusted(
                      true,
                      startedOn_,
                      pan_ ? pan_->translationInView(shared_from_this()).value_or(ipr::Point{}).x : 0,
                      true
                  )
                : knobPositionOn(on, false);
    if (animated) {
        switchToStaticMode(false);
    } else {
        knobPosition_ = knobPositionTarget_;
        knobVelocity_ = 0;
    }
    // The lens's completion returns the well to static mode when its lift animation finishes; UiUi's lens
    // reports no completion, so the well's own animation does.
    knobView_->setLifted(pressed, animated);
    if (!animated) {
        switchToStaticMode(true);
    }
    setNeedsAnimationUpdate();
    updateAppearance();
}

void SwitchModernVisualElement::transitionWellViewToPressed(bool, bool on, bool animated) {
    const auto presented = wellImagePresentedPosition();
    // The model position moves to the target at once.
    wellImagePosition_ = wellPositionOn(on);
    if (animated) {
        switchToStaticMode(false);
        // A spring animation from the presented position, with no initial velocity, replaces any running
        // one, whose completion then reports that it did not finish (and so changes nothing).
        const Spring spring = wellSpring(on);
        wellPositionAnimation_ = WellPositionAnimation{
            wellImagePosition_.x,
            presented.x,
            0,
            0,
            spring.mass(),
            spring.stiffness(),
            spring.damping(),
            spring.settlingDuration(1.0, 0.0, 0.001)
        };
        setNeedsAnimationUpdate();
    } else {
        // +performWithoutAnimation: sets the model position; a running animation keeps running.
        switchToStaticMode(true);
    }
    updateAppearance();
}

ipr::Point SwitchModernVisualElement::wellImagePresentedPosition() const {
    if (wellPositionAnimation_) {
        return {wellPositionAnimation_->position, wellImagePosition_.y};
    }
    return wellImagePosition_;
}

double SwitchModernVisualElement::knobPositionOn(bool on, bool pressed) const {
    return knobPositionAdjusted(false, on, 0, pressed);
}

double
SwitchModernVisualElement::knobPositionAdjusted(bool adjusted, bool on, double offset, bool pressed) const {
    const bool reversed = shouldReverseLayoutDirection();
    const double onPosition = reversed ? knobMinimumPosition : knobMaximumPosition;
    const double offPosition = reversed ? knobMaximumPosition : knobMinimumPosition;
    double position = on ? onPosition : offPosition;
    if (adjusted) {
        const double raw = position + offset;
        const double clamped = std::clamp(raw, knobMinimumPosition, knobMaximumPosition);
        const double limit = raw < knobMinimumPosition ? -12.0 : 12.0;
        position = clamped + limit * (1 - 1 / ((raw - clamped) / limit * 0.55 + 1));
    }
    // UIRoundToViewScale rounds the knob's origin for its bounds.
    const double width = (pressed ? knobPressedSize : knobRestingSize).width;
    return roundToScale(position - width / 2, traitCollection().displayScale) + width / 2;
}

ipr::Point SwitchModernVisualElement::wellPositionOn(bool on) const {
    // The gradient's on end fills the well when its left edge meets the element's left edge; in a
    // reversed element the flipped gradient does so when its right edge meets the element's right edge.
    const auto size = switchWellImageView_->bounds().size;
    // UIKit reads the element's frame width; the element has no transform, so it is its bounds width.
    const double width = bounds().size.width;
    const double x = on == shouldReverseLayoutDirection() ? width - size.width / 2 : size.width / 2;
    // UIRoundToViewScale rounds the origin for the anchor point (0.5, 0.5).
    const double scale = traitCollection().displayScale;
    return {
        roundToScale(x - size.width / 2, scale) + size.width / 2,
        roundToScale(wellImageCenterY - size.height / 2, scale) + size.height / 2
    };
}

std::shared_ptr<const Image> SwitchModernVisualElement::effectiveGradientImage() const {
    // Tint the gradient with the resolved on color and mirror it in right-to-left layouts.
    const auto track = Image::named("Switch/Track", ResourceBundle::builtIn());
    auto gradient = track ? track->withTintColor(effectiveOnTintColor()) : nullptr;
    if (gradient && shouldReverseLayoutDirection()) {
        gradient = gradient->withHorizontallyFlippedOrientation();
    }
    return gradient;
}

void SwitchModernVisualElement::updateAppearance() {
    if (switchWellImageView_) {
        const auto position = wellImagePresentedPosition();
        const auto size = switchWellImageView_->bounds().size;
        switchWellImageView_->setFrame(
            {position.x - size.width / 2, position.y - size.height / 2, size.width, size.height}
        );
    }
    if (knobView_) {
        knobView_->setTintColor(on_ ? effectiveOnTintColor() : effectiveTintColor());
        knobView_->setLensGeometry({knobPosition_, knobCenterY}, knobRestingSize, knobPressedSize);
    }
}

void SwitchModernVisualElement::didMoveToWindow() {
    View::didMoveToWindow();
    // Presentation values do not survive leaving the render tree: the knob and the well show their
    // model values.
    knobPosition_ = knobPositionTarget_ = knobPositionOn(on_, false);
    knobVelocity_ = 0;
    timestamp_.reset();
    knobView_->forceUnliftWithoutAnimations();
    if (wellPositionAnimation_) {
        wellPositionAnimation_.reset();
        animationDidStop(true);
    }
    updateAppearance();
}

bool SwitchModernVisualElement::advanceAnimations(double timestamp) {
    if (!std::isfinite(timestamp) || (timestamp_ && timestamp < *timestamp_)) {
        return true;
    }
    const double dt = timestamp_ ? timestamp - *timestamp_ : 0;
    timestamp_ = timestamp;
    Spring::fromResponse(0.3, 1).update(knobPosition_, knobVelocity_, knobPositionTarget_, dt);
    if (auto &animation = wellPositionAnimation_) {
        const double step = std::min(dt, animation->duration - animation->elapsed);
        if (step > 0) {
            Spring::fromPhysical(animation->mass, animation->stiffness, animation->damping)
                .update(animation->position, animation->velocity, animation->toValue, step);
        }
        animation->elapsed += dt;
        if (animation->elapsed >= animation->duration) {
            // The animation is removed at its duration, and the layer shows its model position.
            wellPositionAnimation_.reset();
            animationDidStop(true);
        }
    }
    const bool knobMoving =
        std::abs(knobPosition_ - knobPositionTarget_) > 0.0001 || std::abs(knobVelocity_) > 0.001;
    const bool pending = pressed_ || knobMoving || wellPositionAnimation_.has_value();
    if (!knobMoving) {
        knobPosition_ = knobPositionTarget_;
        knobVelocity_ = 0;
    }
    if (!pending) {
        timestamp_.reset();
    }
    updateAppearance();
    return pending;
}

} // namespace uiui::detail
