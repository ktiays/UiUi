//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/Slider/Internal/SliderGlassVisualElement.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "UiUi/Views/Slider/Slider.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace uiui::detail {
namespace {
constexpr ipr::Size defaultThumbRestingSize{37.0, 24.0};
constexpr double liftedThumbScale = 1.55;
constexpr double minimumThumbHitSize = 48.0;
constexpr double thumblessExpansionFactor = 2.4;
constexpr double stretchLimitPoints = 12.0;
constexpr double rubberbandCoefficient = 0.55;
constexpr double acceleratedThumbFillRange = 0.02;

constexpr double driftFactor = 0.27;
constexpr double stretchWidthFactor = 1.0 - driftFactor;     // 0.73
constexpr double driftTranslationFactor = driftFactor + 0.5; // 0.77
constexpr double squishFactor = 0.92;
constexpr double minSquishPoints = 4.0;

constexpr double programmaticSpringResponse = 0.4;
constexpr double programmaticSpringDamping = 0.8;
constexpr double interactivePanSpringResponse = 0.4;
constexpr double interactivePanSpringDamping = 1.0;
constexpr double pressScaleSpringResponse = 0.8;
constexpr double pressScaleSpringDamping = 0.9;

constexpr double releaseProjectionSeconds = 0.099;
constexpr double releaseProjectionThresholdPoints = 10.0;

constexpr double disabledElementAlpha = 0.5;

constexpr double minEdgeFeedbackIntensity = 0.3;
constexpr double maxEdgeFeedbackIntensity = 0.6;

LiquidLensRestingShadow defaultThumbRestingShadow() {
    return LiquidLensRestingShadow{
        Color::black(),
        0.14,
        5.0,
        {0.0, 1.0},
    };
}

Color defaultMaximumTrackColor() {
    return Color::dynamic([](const TraitCollection &traits) {
        if (traits.userInterfaceStyle == UserInterfaceStyle::Dark) {
            return Color::withWhite(1.0f, 0.1f);
        }
        return Color::withWhite(0.0f, 0.1f);
    });
}

double rubberbandNormalizedValue(double rawU, double trackLength) {
    if (trackLength <= 0.0) {
        return std::clamp(rawU, 0.0, 1.0);
    }
    const double s = stretchLimitPoints / trackLength;
    if (rawU > 1.0) {
        const double excess = rawU - 1.0;
        return 1.0 + s * (1.0 - 1.0 / (rubberbandCoefficient * (excess / s) + 1.0));
    }
    if (rawU < 0.0) {
        const double excess = -rawU;
        return -s * (1.0 - 1.0 / (rubberbandCoefficient * (excess / s) + 1.0));
    }
    return rawU;
}

double remapAcceleratedBarEdge(double edgeX, double trackWidth, double thumbWidth) {
    if (trackWidth <= 0.0) {
        return edgeX;
    }
    const double p = std::clamp(edgeX / trackWidth, 0.0, 1.0);
    double effectiveThumb = thumbWidth;
    if (p <= acceleratedThumbFillRange) {
        effectiveThumb = thumbWidth * (p / acceleratedThumbFillRange);
    } else if (p >= 1.0 - acceleratedThumbFillRange) {
        effectiveThumb = thumbWidth * ((1.0 - p) / acceleratedThumbFillRange);
    }
    return std::clamp(0.5 * effectiveThumb + p * (trackWidth - effectiveThumb), 0.0, trackWidth);
}
} // namespace

std::shared_ptr<SliderGlassVisualElement> SliderGlassVisualElement::create() {
    auto element = std::make_shared<SliderGlassVisualElement>();
    element->initSubviews();
    return element;
}

SliderGlassVisualElement::SliderGlassVisualElement() {
    layer()->setName("SliderGlassVisualElement");
}

SliderGlassVisualElement::~SliderGlassVisualElement() = default;

void SliderGlassVisualElement::initSubviews() {
    pressScaleSpring_.snap(1.0);

    clipView_ = std::make_shared<View>();
    clipView_->layer()->setName("SliderTrackClip");
    clipView_->setClipsToBounds(true);
    clipView_->setUserInteractionEnabled(false);
    clipView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    clipView_->layer()->setAllowsEdgeAntialiasing(true);

    trackView_ = std::make_shared<View>();
    trackView_->layer()->setName("SliderMaximumTrack");
    trackView_->setUserInteractionEnabled(false);
    trackView_->layer()->setAllowsEdgeAntialiasing(true);
    clipView_->addSubview(trackView_);

    barView_ = std::make_shared<View>();
    barView_->layer()->setName("SliderMinimumTrack");
    barView_->setUserInteractionEnabled(false);
    barView_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    barView_->layer()->setAllowsEdgeAntialiasing(true);
    clipView_->addSubview(barView_);

    addSubview(clipView_);

    lensView_ = std::make_shared<LiquidLensView>(LiquidLensStyle::Small);
    lensView_->setUserInteractionEnabled(false);
    lensView_->setWarpsContentBelow(false);
    lensView_->setRestingBackgroundColor(Color::white());
    lensView_->setRestingShadow(defaultThumbRestingShadow());
    addSubview(lensView_);
}

void SliderGlassVisualElement::attach(
    const std::shared_ptr<Slider> &slider, const std::shared_ptr<SliderDataModel> &data
) {
    slider_ = slider;
    data_ = data;
    valueSpring_.snap(data_->normalizedValue());
    pressScaleSpring_.snap(1.0);

    const auto self = std::static_pointer_cast<SliderGlassVisualElement>(shared_from_this());
    const auto delegate = std::static_pointer_cast<GestureRecognizerDelegate>(self);

    expansionGesture_ = std::make_shared<LongPressGestureRecognizer>(0.0);
    expansionGesture_->setAllowableMovement(std::numeric_limits<double>::max());
    expansionGesture_->setCancelsTouchesInView(false);
    expansionGesture_->setDelegate(delegate);
    expansionGesture_->addTarget(self, &SliderGlassVisualElement::handleExpansionGesture);
    slider->addGestureRecognizer(expansionGesture_);

    pan_ = std::make_shared<PanGestureRecognizer>();
    pan_->setHysteresis(0.0);
    pan_->setCancelsTouchesInView(false);
    pan_->setKeepTouchesOnContinuation(true);
    pan_->setAllowedScrollTypesMask(ScrollTypeMask::All);
    pan_->setDelegate(delegate);
    pan_->addTarget(self, &SliderGlassVisualElement::handlePan);
    slider->addGestureRecognizer(pan_);

    feedbackGenerator_ = ImpactFeedbackGenerator::create(ImpactFeedbackStyle::Rigid, slider);

    didSetMinimumValueImage();
    didSetMaximumValueImage();
    didSetThumbImageForState(ControlState::Normal);
    updateColorsAndThumbAppearance();
    didUpdateSliderStyle();
    updateBoundaryFeedback(data_->normalizedValue(), false);
    applyPresentationState();
}

bool SliderGlassVisualElement::layoutsRightToLeft() const {
    if (const auto slider = slider_.lock()) {
        return slider->effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    }
    return effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
}

ipr::Size SliderGlassVisualElement::restingThumbSize() const {
    if (thumbImageView_ && thumbImageView_->image()) {
        return thumbImageView_->image()->size();
    }
    return defaultThumbRestingSize;
}

ipr::Size SliderGlassVisualElement::liftedThumbSize() const {
    const ipr::Size resting = restingThumbSize();
    if (thumbImageView_) {
        return resting;
    }
    return {resting.width * liftedThumbScale, resting.height * liftedThumbScale};
}

std::shared_ptr<const Image> SliderGlassVisualElement::currentThumbImage() const {
    return thumbImageView_ ? thumbImageView_->image() : nullptr;
}

void SliderGlassVisualElement::setValue(float, bool animated) {
    if (!data_) {
        return;
    }
    const double target = data_->normalizedValue();
    updateBoundaryFeedback(std::clamp(target, 0.0, 1.0), false);
    if (animated && ViewAnimationState::areAnimationsEnabled()) {
        valueSpring_.retarget(target, programmaticSpringResponse, programmaticSpringDamping);
        setNeedsAnimationUpdate();
    } else {
        valueSpring_.snap(target);
        if (!pressScaleSpring_.isAnimating()) {
            animationTimestamp_.reset();
        }
    }
    applyPresentationState();
}

void SliderGlassVisualElement::didSetValues() {
    if (!data_) {
        return;
    }
    const double target = data_->normalizedValue();
    valueSpring_.snap(target);
    updateBoundaryFeedback(std::clamp(target, 0.0, 1.0), false);
    applyPresentationState();
}

void SliderGlassVisualElement::didUpdateSliderStyle() {
    const auto slider = slider_.lock();
    if (!slider || !lensView_) {
        return;
    }
    if (slider->sliderStyle() == SliderStyle::Thumbless) {
        lensView_->forceUnliftWithoutAnimations();
        lensView_->removeFromSuperview();
    } else if (!lensView_->superview()) {
        addSubview(lensView_);
        updateSubviewOrder();
    }
    const double targetScale = (isInteractivelyChanging_ && slider->sliderStyle() == SliderStyle::Thumbless)
                                   ? thumblessExpansionFactor
                                   : 1.0;
    pressScaleSpring_.snap(targetScale);
    applyPresentationState();
}

void SliderGlassVisualElement::didSetMinimumTrackTintColor() {
    updateColorsAndThumbAppearance();
}

void SliderGlassVisualElement::didSetMaximumTrackTintColor() {
    updateColorsAndThumbAppearance();
}

void SliderGlassVisualElement::didSetThumbTintColor() {
    didSetThumbImageForState(ControlState::Normal);
    updateColorsAndThumbAppearance();
}

void SliderGlassVisualElement::didSetThumbImageForState(ControlState) {
    if (!data_ || !lensView_) {
        return;
    }
    const auto normalImage = data_->thumbImage(ControlState::Normal);
    if (normalImage) {
        if (!thumbImageView_) {
            thumbImageView_ = std::make_shared<ImageView>(normalImage);
            thumbImageView_->layer()->setName("SliderCustomThumbImage");
            thumbImageView_->setUserInteractionEnabled(false);
            lensView_->addSubview(thumbImageView_);
        } else {
            thumbImageView_->setImage(normalImage);
        }
    } else if (thumbImageView_) {
        thumbImageView_->removeFromSuperview();
        thumbImageView_.reset();
    }
    updateColorsAndThumbAppearance();
    applyPresentationState();
}

void SliderGlassVisualElement::didSetMinimumValueImage() {
    if (!data_) {
        return;
    }
    const auto &image = data_->minimumValueImage();
    if (image) {
        if (!minimumView_) {
            minimumView_ = std::make_shared<ImageView>(image);
            minimumView_->layer()->setName("SliderMinimumValueImage");
            minimumView_->setUserInteractionEnabled(false);
            addSubview(minimumView_);
            updateSubviewOrder();
        } else {
            minimumView_->setImage(image);
        }
    } else if (minimumView_) {
        minimumView_->removeFromSuperview();
        minimumView_.reset();
    }
    applyPresentationState();
}

void SliderGlassVisualElement::didSetMaximumValueImage() {
    if (!data_) {
        return;
    }
    const auto &image = data_->maximumValueImage();
    if (image) {
        if (!maximumView_) {
            maximumView_ = std::make_shared<ImageView>(image);
            maximumView_->layer()->setName("SliderMaximumValueImage");
            maximumView_->setUserInteractionEnabled(false);
            addSubview(maximumView_);
            updateSubviewOrder();
        } else {
            maximumView_->setImage(image);
        }
    } else if (maximumView_) {
        maximumView_->removeFromSuperview();
        maximumView_.reset();
    }
    applyPresentationState();
}

void SliderGlassVisualElement::updateSubviewOrder() {
    if (clipView_ && clipView_->superview().get() == this) {
        insertSubview(clipView_, 0);
    }
    if (lensView_ && lensView_->superview().get() == this) {
        addSubview(lensView_);
    }
}

void SliderGlassVisualElement::updateColorsAndThumbAppearance() {
    if (!data_) {
        return;
    }
    if (trackView_) {
        trackView_->setBackgroundColor(data_->maximumTrackTintColor().value_or(defaultMaximumTrackColor()));
    }
    if (barView_) {
        const Color resolvedMinTrack = data_->minimumTrackTintColor().value_or(tintColor());
        barView_->setBackgroundColor(resolvedMinTrack);
        barView_->setAlpha(data_->isMinimumTrackVisible() ? 1.0 : 0.0);
    }
    if (lensView_) {
        if (thumbImageView_) {
            lensView_->setRestingBackgroundColor(Color::clear());
            lensView_->setRestingShadow(std::nullopt);
        } else {
            lensView_->setRestingBackgroundColor(data_->thumbTintColor().value_or(Color::white()));
            lensView_->setRestingShadow(defaultThumbRestingShadow());
        }
        lensView_->setTintColor(
            data_->thumbTintColor() ? data_->thumbTintColor() : data_->minimumTrackTintColor()
        );
    }
}

void SliderGlassVisualElement::setEnabled(bool enabled) {
    enabled_ = enabled;
    setAlpha(enabled ? 1.0 : disabledElementAlpha);
    setUserInteractionEnabled(enabled);
    if (expansionGesture_) {
        expansionGesture_->setEnabled(enabled);
    }
    if (pan_) {
        pan_->setEnabled(enabled);
    }
}

bool SliderGlassVisualElement::shouldReceiveTouch(
    const GestureRecognizer &gestureRecognizer, const Touch &touch
) {
    if (&gestureRecognizer == expansionGesture_.get()) {
        lastTouchKind_ = touch.type();
    }
    return true;
}

bool SliderGlassVisualElement::shouldRecognizeSimultaneously(
    const GestureRecognizer &first, const GestureRecognizer &second
) {
    return (&first == expansionGesture_.get() && &second == pan_.get()) ||
           (&first == pan_.get() && &second == expansionGesture_.get());
}

bool SliderGlassVisualElement::gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) {
    const auto slider = slider_.lock();
    const bool sliderActive = isInteractivelyChanging_ || panActive_ ||
                              (expansionGesture_ && (expansionGesture_->state() == GestureState::Began ||
                                                     expansionGesture_->state() == GestureState::Changed));

    if (&gestureRecognizer != expansionGesture_.get() && &gestureRecognizer != pan_.get()) {
        if (sliderActive) {
            return false;
        }
        if (gestureRecognizer.isGestureType(GestureType::ParallaxTransitionPan)) {
            return true;
        }
        const auto *pan = dynamic_cast<const PanGestureRecognizer *>(&gestureRecognizer);
        if (gestureRecognizer.isGestureType(GestureType::Pan) && pan && pan->minimumNumberOfTouches() <= 1) {
            if (slider && data_ && slider->isEnabled() && slider->isUserInteractionEnabled() &&
                data_->isThumbEnabled()) {
                const auto self = shared_from_this();
                auto movement = pan->translationInView(self).value_or(ipr::Point{});
                if (movement.x == 0.0 && movement.y == 0.0) {
                    movement = pan->velocityInView(self).value_or(ipr::Point{});
                }
                if (std::abs(movement.x) > std::abs(movement.y)) {
                    return false;
                }
            }
        }
        return View::gestureRecognizerShouldBegin(gestureRecognizer);
    }

    if (!slider || !data_) {
        return false;
    }
    if (!slider->isEnabled() || !slider->isUserInteractionEnabled() || !data_->isThumbEnabled()) {
        return false;
    }
    const auto location = gestureRecognizer.locationInView(shared_from_this());
    if (!location) {
        return false;
    }
    return shouldBeginAtLocation(*location, *slider);
}

bool SliderGlassVisualElement::shouldBeginAtLocation(ipr::Point pointInElement, const Slider &slider) const {
    if (slider.sliderStyle() == SliderStyle::Thumbless) {
        return true;
    }
    if (isInteractivelyChanging_ ||
        (expansionGesture_ && (expansionGesture_->state() == GestureState::Began ||
                               expansionGesture_->state() == GestureState::Changed)) ||
        (data_ && data_->isTrackEnabled())) {
        return true;
    }
    if (!lensView_) {
        return false;
    }
    const ipr::Rect presentedLens = lensView_->lensRect();
    const ipr::Point lensCenter{
        presentedLens.origin.x + presentedLens.size.width * 0.5,
        presentedLens.origin.y + presentedLens.size.height * 0.5,
    };
    const ipr::Size modelLensSize = lensView_->isLifted() ? liftedThumbSize() : restingThumbSize();
    const double hitWidth = std::max(minimumThumbHitSize, modelLensSize.width);
    const double hitHeight = std::max(minimumThumbHitSize, modelLensSize.height);
    const ipr::Rect hitRect{
        lensCenter.x - hitWidth * 0.5,
        lensCenter.y - hitHeight * 0.5,
        hitWidth,
        hitHeight,
    };
    return pointInElement.x >= hitRect.origin.x && pointInElement.x < hitRect.origin.x + hitRect.size.width &&
           pointInElement.y >= hitRect.origin.y && pointInElement.y < hitRect.origin.y + hitRect.size.height;
}

void SliderGlassVisualElement::handleExpansionGesture() {
    const auto slider = slider_.lock();
    if (!slider || !data_ || !expansionGesture_) {
        return;
    }

    const GestureState state = expansionGesture_->state();
    if (state == GestureState::Began) {
        isInteractivelyChanging_ = true;
        if (feedbackGenerator_) {
            feedbackGenerator_->activate();
        }
        if (slider->sliderStyle() == SliderStyle::Thumbless) {
            pressScaleSpring_.retarget(
                thumblessExpansionFactor, pressScaleSpringResponse, pressScaleSpringDamping
            );
            setNeedsAnimationUpdate();
        } else if (lensView_) {
            lensView_->setLifted(true, true);
        }

        if (lastTouchKind_ == PointerKind::Mouse &&
            (slider->sliderStyle() == SliderStyle::Thumbless || data_->isTrackEnabled())) {
            if (const auto location = expansionGesture_->locationInView(shared_from_this())) {
                const ipr::Rect nominalTrack = slider->trackRectForBounds(bounds());
                double t = nominalTrack.size.width > 0.0
                               ? std::clamp(
                                     (location->x - nominalTrack.origin.x) / nominalTrack.size.width, 0.0, 1.0
                                 )
                               : 0.0;
                if (layoutsRightToLeft()) {
                    t = 1.0 - t;
                }
                const float targetValue =
                    data_->minimumValue() +
                    static_cast<float>(t) * (data_->maximumValue() - data_->minimumValue());
                const bool changed = data_->setValue(targetValue);
                const double clampedNorm = data_->normalizedValue();
                valueSpring_.retarget(clampedNorm, programmaticSpringResponse, programmaticSpringDamping);
                setNeedsAnimationUpdate();
                updateBoundaryFeedback(clampedNorm, true);
                if (changed) {
                    if (slider->isContinuous()) {
                        slider->sendActionsForControlEvents(ControlEvent::ValueChanged);
                    } else {
                        hasPendingNonContinuousEvent_ = true;
                    }
                }
            }
        }
        applyPresentationState();
        return;
    }

    if (state == GestureState::Ended || state == GestureState::Cancelled || state == GestureState::Failed) {
        isInteractivelyChanging_ = false;
        if (slider->sliderStyle() == SliderStyle::Thumbless) {
            pressScaleSpring_.retarget(1.0, pressScaleSpringResponse, pressScaleSpringDamping);
            setNeedsAnimationUpdate();
        } else if (lensView_) {
            lensView_->setLifted(false, true);
        }
        if (feedbackGenerator_ && feedbackGenerator_->isActive()) {
            feedbackGenerator_->deactivate();
        }
        applyPresentationState();
        if (!panActive_ && hasPendingNonContinuousEvent_) {
            hasPendingNonContinuousEvent_ = false;
            slider->sendActionsForControlEvents(ControlEvent::ValueChanged);
        }
    }
}

void SliderGlassVisualElement::handlePan() {
    const auto slider = slider_.lock();
    if (!slider || !data_ || !pan_) {
        return;
    }

    const auto self = shared_from_this();
    const GestureState state = pan_->state();
    const ipr::Rect nominalTrack = slider->trackRectForBounds(bounds());
    const double trackLength = nominalTrack.size.width;
    const bool isRTL = layoutsRightToLeft();
    const double speedMultiplier = static_cast<double>(data_->sliderSpeedMultiplier());

    if (state == GestureState::Began || state == GestureState::Changed) {
        if (state == GestureState::Began) {
            panTarget_ = valueSpring_.value_;
            previousPanTranslation_ = 0.0;
            panActive_ = true;
        }
        const double tx = pan_->translationInView(self).value_or(ipr::Point{}).x;
        const double deltaX = (tx - previousPanTranslation_) * speedMultiplier;
        previousPanTranslation_ = tx;
        if (trackLength > 0.0) {
            const double signedDeltaX = isRTL ? -deltaX : deltaX;
            panTarget_ += signedDeltaX / trackLength;
        }

        valueSpring_.retarget(panTarget_, interactivePanSpringResponse, interactivePanSpringDamping);
        setNeedsAnimationUpdate();

        const double clampedTarget = std::clamp(panTarget_, 0.0, 1.0);
        const float nextValue = data_->minimumValue() + static_cast<float>(clampedTarget) *
                                                            (data_->maximumValue() - data_->minimumValue());
        const bool changed = data_->setValue(nextValue);
        updateBoundaryFeedback(clampedTarget, true);
        applyPresentationState();

        if (changed) {
            if (slider->isContinuous()) {
                slider->sendActionsForControlEvents(ControlEvent::ValueChanged);
            } else {
                hasPendingNonContinuousEvent_ = true;
            }
        }
        return;
    }

    if (state == GestureState::Ended || state == GestureState::Cancelled || state == GestureState::Failed) {
        const double vx = pan_->velocityInView(self).value_or(ipr::Point{}).x;
        const double vNorm = trackLength > 0.0 ? ((isRTL ? -vx : vx) * speedMultiplier / trackLength) : 0.0;
        const double projected = valueSpring_.value_ + releaseProjectionSeconds * vNorm;
        const double releaseCandidate =
            (trackLength > 0.0 &&
             std::abs(projected - valueSpring_.value_) >= releaseProjectionThresholdPoints / trackLength)
                ? projected
                : panTarget_;
        const double clampedReleaseTarget =
            (data_->maximumValue() > data_->minimumValue()) ? std::clamp(releaseCandidate, 0.0, 1.0) : 0.0;

        panTarget_ = clampedReleaseTarget;
        previousPanTranslation_ = 0.0;
        panActive_ = false;

        valueSpring_.retarget(
            clampedReleaseTarget, interactivePanSpringResponse, interactivePanSpringDamping
        );
        setNeedsAnimationUpdate();

        const float nextValue = data_->minimumValue() + static_cast<float>(clampedReleaseTarget) *
                                                            (data_->maximumValue() - data_->minimumValue());
        const bool changed = data_->setValue(nextValue);
        updateBoundaryFeedback(clampedReleaseTarget, true);
        applyPresentationState();

        if (slider->isContinuous()) {
            if (changed) {
                slider->sendActionsForControlEvents(ControlEvent::ValueChanged);
            }
        } else {
            if (changed) {
                hasPendingNonContinuousEvent_ = true;
            }
            if (!isInteractivelyChanging_ && hasPendingNonContinuousEvent_) {
                hasPendingNonContinuousEvent_ = false;
                slider->sendActionsForControlEvents(ControlEvent::ValueChanged);
            }
        }
    }
}

void SliderGlassVisualElement::updateBoundaryFeedback(double clampedNormalizedValue, bool interactive) {
    const auto slider = slider_.lock();
    if (!slider) {
        return;
    }

    const double displayScale = traitCollection().displayScale > 0.0 ? traitCollection().displayScale : 1.0;
    const ipr::Rect nominalTrack = slider->trackRectForBounds(bounds());
    const double epsilon = nominalTrack.size.width > 0.0
                               ? std::clamp((1.0 / displayScale) / nominalTrack.size.width, 0.0001, 1.0)
                               : 0.0001;

    int nextRegion = 2;
    if (clampedNormalizedValue < epsilon) {
        nextRegion = 1;
    } else if (clampedNormalizedValue > 1.0 - epsilon) {
        nextRegion = 3;
    }

    if (nextRegion == currentFeedbackRegion_) {
        return;
    }

    const int previousRegion = currentFeedbackRegion_;
    currentFeedbackRegion_ = nextRegion;
    if (!interactive || previousRegion == 0 || !feedbackGenerator_) {
        return;
    }

    if (nextRegion != 1 && nextRegion != 3) {
        return;
    }

    const bool isRTL = layoutsRightToLeft();
    const double visualT = isRTL ? (1.0 - clampedNormalizedValue) : clampedNormalizedValue;
    ipr::Point pointInElement{
        nominalTrack.origin.x + nominalTrack.size.width * visualT,
        nominalTrack.origin.y + nominalTrack.size.height * 0.5,
    };
    if (slider->sliderStyle() != SliderStyle::Thumbless && lensView_) {
        const ipr::Rect lens = lensView_->lensRect();
        pointInElement = {
            lens.origin.x + lens.size.width * 0.5,
            lens.origin.y + lens.size.height * 0.5,
        };
    }

    const ipr::Point locationInSlider = convertPointToView(pointInElement, slider).value_or(pointInElement);
    const double intensity = (nextRegion == 1) ? minEdgeFeedbackIntensity : maxEdgeFeedbackIntensity;
    feedbackGenerator_->impactOccurred(intensity, locationInSlider);
}

void SliderGlassVisualElement::applyPresentationState() {
    const auto slider = slider_.lock();
    if (!slider || !data_ || !clipView_ || !trackView_ || !barView_) {
        return;
    }

    View::performWithoutAnimation([&] {
        const ipr::Rect elemBounds = bounds();
        const ipr::Rect nominalTrack = slider->trackRectForBounds(elemBounds);
        const double nominalWidth = nominalTrack.size.width;
        const double nominalHeight = nominalTrack.size.height;
        const ipr::Point nominalCenter{
            nominalTrack.origin.x + nominalWidth * 0.5,
            nominalTrack.origin.y + nominalHeight * 0.5,
        };
        const bool isRTL = layoutsRightToLeft();
        const bool isThumbless = (slider->sliderStyle() == SliderStyle::Thumbless);

        const double u = rubberbandNormalizedValue(valueSpring_.value_, nominalWidth);
        const double overflow = (u < 0.0) ? u : std::max(u - 1.0, 0.0);
        const double pixelOverflow = nominalWidth * overflow;
        const double absOverflow = std::abs(pixelOverflow);

        const double stretchedWidth = std::max(0.0, nominalWidth + stretchWidthFactor * absOverflow);
        const double pressScale = isThumbless ? pressScaleSpring_.value_ : 1.0;
        const double expandedHeight = nominalHeight * pressScale;
        const double minSquishedHeight =
            std::max(0.0, std::min(expandedHeight * squishFactor, expandedHeight - minSquishPoints));
        const double tSquish = std::clamp(absOverflow / stretchLimitPoints, 0.0, 1.0);
        const double squishedHeight = expandedHeight * (1.0 - tSquish) + minSquishedHeight * tSquish;

        const double tx = (isRTL ? -driftTranslationFactor : driftTranslationFactor) * pixelOverflow;
        clipView_->setBounds({0.0, 0.0, stretchedWidth, squishedHeight});
        clipView_->setCenter(nominalCenter);
        clipView_->setTransform(ipr::Transform3D::translation(tx, 0));

        const double cornerRadius = std::min(stretchedWidth, squishedHeight) * 0.5;
        clipView_->layer()->setCornerRadius(cornerRadius);

        trackView_->setFrame({0.0, 0.0, stretchedWidth, squishedHeight});

        const double hasSpan = (data_->maximumValue() > data_->minimumValue());
        const double clampedU = hasSpan ? std::clamp(u, 0.0, 1.0) : 0.0;
        const double rawBarMinX = isRTL ? stretchedWidth * (1.0 - clampedU) : 0.0;
        const double rawBarMaxX = isRTL ? stretchedWidth : stretchedWidth * clampedU;

        const ipr::Size restingSize = restingThumbSize();
        const double barMinX =
            isThumbless ? rawBarMinX : remapAcceleratedBarEdge(rawBarMinX, stretchedWidth, restingSize.width);
        const double barMaxX =
            isThumbless ? rawBarMaxX : remapAcceleratedBarEdge(rawBarMaxX, stretchedWidth, restingSize.width);
        barView_->setFrame({barMinX, 0.0, std::max(0.0, barMaxX - barMinX), squishedHeight});
        barView_->layer()->setCornerRadius(cornerRadius);

        const ipr::Rect liveClipFrame{
            nominalCenter.x - stretchedWidth * 0.5 + tx,
            nominalCenter.y - squishedHeight * 0.5,
            stretchedWidth,
            squishedHeight,
        };

        if (lensView_) {
            lensView_->setFrame(elemBounds);
            if (!isThumbless) {
                const double effectiveT = isRTL ? (1.0 - clampedU) : clampedU;
                double thumbX =
                    liveClipFrame.origin.x + (liveClipFrame.size.width - restingSize.width) * effectiveT;
                double thumbY =
                    liveClipFrame.origin.y + (liveClipFrame.size.height - restingSize.height) * 0.5;
                if (!isInteractivelyChanging_ && !valueSpring_.isAnimating() &&
                    !pressScaleSpring_.isAnimating()) {
                    thumbX = std::round(thumbX);
                    thumbY = std::round(thumbY);
                }
                const ipr::Point thumbCenter{
                    thumbX + restingSize.width * 0.5,
                    thumbY + restingSize.height * 0.5,
                };
                lensView_->setLensGeometry(thumbCenter, restingSize, liftedThumbSize());
                if (thumbImageView_) {
                    thumbImageView_->setFrame({
                        thumbCenter.x - restingSize.width * 0.5,
                        thumbCenter.y - restingSize.height * 0.5,
                        restingSize.width,
                        restingSize.height,
                    });
                }
            }
        }

        const double leftShift = liveClipFrame.origin.x - nominalTrack.origin.x;
        const double rightShift = (liveClipFrame.origin.x + liveClipFrame.size.width) -
                                  (nominalTrack.origin.x + nominalTrack.size.width);

        if (minimumView_) {
            const ipr::Rect minRect = slider->minimumValueImageRectForBounds(elemBounds);
            const double dx = isRTL ? rightShift : leftShift;
            minimumView_->setFrame({
                minRect.origin.x + dx,
                minRect.origin.y,
                minRect.size.width,
                minRect.size.height,
            });
        }
        if (maximumView_) {
            const ipr::Rect maxRect = slider->maximumValueImageRectForBounds(elemBounds);
            const double dx = isRTL ? leftShift : rightShift;
            maximumView_->setFrame({
                maxRect.origin.x + dx,
                maxRect.origin.y,
                maxRect.size.width,
                maxRect.size.height,
            });
        }
    });
}

void SliderGlassVisualElement::layoutSubviews() {
    View::layoutSubviews();
    applyPresentationState();
}

void SliderGlassVisualElement::didMoveToWindow() {
    View::didMoveToWindow();
    animationTimestamp_.reset();
    if (!window()) {
        isInteractivelyChanging_ = false;
        panActive_ = false;
        hasPendingNonContinuousEvent_ = false;
        if (data_) {
            valueSpring_.snap(data_->normalizedValue());
        }
        pressScaleSpring_.snap(1.0);
        if (lensView_) {
            lensView_->forceUnliftWithoutAnimations();
        }
        if (feedbackGenerator_ && feedbackGenerator_->isActive()) {
            feedbackGenerator_->deactivate();
        }
    }
    applyPresentationState();
}

void SliderGlassVisualElement::tintColorDidChange() {
    View::tintColorDidChange();
    updateColorsAndThumbAppearance();
}

void SliderGlassVisualElement::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    updateColorsAndThumbAppearance();
    applyPresentationState();
}

bool SliderGlassVisualElement::advanceAnimations(double timestamp) {
    if (!std::isfinite(timestamp) || (animationTimestamp_ && timestamp < *animationTimestamp_)) {
        return true;
    }
    const double dt = animationTimestamp_ ? (timestamp - *animationTimestamp_) : 0.0;
    animationTimestamp_ = timestamp;

    const bool valueMoving = dt > 0.0 ? valueSpring_.advance(dt) : valueSpring_.isAnimating();
    const bool scaleMoving = dt > 0.0 ? pressScaleSpring_.advance(dt) : pressScaleSpring_.isAnimating();

    applyPresentationState();

    const bool pending = valueMoving || scaleMoving;
    if (!pending) {
        animationTimestamp_.reset();
    }
    return pending;
}

} // namespace uiui::detail
