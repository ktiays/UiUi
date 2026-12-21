//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/Stepper/Internal/StepperHorizontalVisualElement.h"
#include "UiUi/Animation/Spring.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Images/ImageConfiguration.h"
#include "UiUi/Views/Stepper/Stepper.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace uiui::detail {
namespace {

constexpr double capsuleCornerRadius = 16.0;
constexpr double customBackgroundCornerRadius = 8.0;

constexpr double defaultDividerWidth = 1.0;

constexpr double dividerPillInsetY = 4.0;
constexpr double dividerPillCornerRadius = 0.5;

constexpr double defaultStepperSymbolPointSize = 17.0;

constexpr double highlightCenterOverlap = 1.0;
constexpr double highlightRestingInset = 4.0;

constexpr double highlightOpacityDampingRatio = 2.0;
constexpr double highlightOpacityResponse = 0.12;
constexpr double highlightSizeDampingRatio = 1.0;
constexpr double highlightSizeResponse = 0.28;
constexpr double highlightReleaseDelayFactor = 0.567;
constexpr double highlightSettlingEpsilon = 0.001;

constexpr double mostlyInsideOutset = 70.0;

constexpr double tierOneRepeatDelay = 0.5;
constexpr double tierTwoRepeatDelay = 0.1;
constexpr double tierThreeRepeatDelay = 0.05;

// Used when custom images are active.
constexpr double disabledElementAlpha = 0.5;

constexpr float segmentHighlightAlpha = 0.08f;

uint64_t normalizedStateKey(ControlState state) {
    auto value = static_cast<uint64_t>(state);
    constexpr auto highlightedBit = static_cast<uint64_t>(ControlState::Highlighted);
    constexpr auto disabledBit = static_cast<uint64_t>(ControlState::Disabled);
    if ((value & highlightedBit) != 0 && (value & disabledBit) != 0) {
        value &= ~disabledBit;
    }
    return value;
}

Color capsuleFillColor() {
    static const Color color = Color::dynamic([](const TraitCollection &traits) {
        if (traits.userInterfaceStyle == UserInterfaceStyle::Dark) {
            return Color(116.0f / 255.0f, 116.0f / 255.0f, 128.0f / 255.0f, 0.18f);
        }
        return Color(118.0f / 255.0f, 118.0f / 255.0f, 128.0f / 255.0f, 0.12f);
    });
    return color;
}

Color segmentHighlightColor() {
    static const Color color = Color::label().withAlphaComponent(segmentHighlightAlpha);
    return color;
}

const Spring &highlightOpacitySpring() {
    static const Spring spring = Spring::fromResponse(highlightOpacityResponse, highlightOpacityDampingRatio);
    return spring;
}

const Spring &highlightSizeSpring() {
    static const Spring spring = Spring::fromResponse(highlightSizeResponse, highlightSizeDampingRatio);
    return spring;
}

double highlightOpacitySettlingDuration() {
    static const double duration =
        highlightOpacitySpring().settlingDuration(1.0, 0.0, highlightSettlingEpsilon);
    return duration;
}

} // namespace

StepperButton::StepperButton() : Button(ButtonType::Custom) {
    setUserInteractionEnabled(false);
}

void StepperButton::setLeft(bool left) {
    if (left_ == left) {
        return;
    }
    left_ = left;
    invalidateContent();
}

ipr::Rect StepperButton::imageRectForContentRect(ipr::Rect contentRect) const {
    contentRect.origin.x += left_ ? 1.0 : 0.5;
    contentRect.size.width = std::max(0.0, contentRect.size.width - 1.5);
    const auto image = currentImage();
    if (!image) {
        return {};
    }
    const auto imageSize = image->size();
    const double scale = std::max(1.0, traitCollection().displayScale);
    const auto roundToScale = [scale](double coordinate) { return std::round(coordinate * scale) / scale; };
    return {
        roundToScale(contentRect.origin.x + (contentRect.size.width - imageSize.width) * 0.5),
        roundToScale(contentRect.origin.y + (contentRect.size.height - imageSize.height) * 0.5),
        imageSize.width,
        imageSize.height
    };
}

std::shared_ptr<StepperHorizontalVisualElement> StepperHorizontalVisualElement::create() {
    auto element = std::make_shared<StepperHorizontalVisualElement>();
    const auto size = initialSize();
    element->setFrame({0.0, 0.0, size.width, size.height});
    element->commonStepperInit();
    return element;
}

StepperHorizontalVisualElement::StepperHorizontalVisualElement() {
    layer()->setName("StepperVisualElement");
}

StepperHorizontalVisualElement::~StepperHorizontalVisualElement() {
    stopTimer();
}

void StepperHorizontalVisualElement::commonStepperInit() {
    setClipsToBounds(true);
    layer()->setCornerRadius(capsuleCornerRadius);
    layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    setBackgroundColor(capsuleFillColor());

    leftBackground_ = std::make_shared<ImageView>();
    leftBackground_->layer()->setName("StepperLeftBackground");
    leftBackground_->setContentGravity(ipr::ContentGravity::Resize);
    addSubview(leftBackground_);

    rightBackground_ = std::make_shared<ImageView>();
    rightBackground_->layer()->setName("StepperRightBackground");
    rightBackground_->setContentGravity(ipr::ContentGravity::Resize);
    addSubview(rightBackground_);

    middleView_ = std::make_shared<ImageView>();
    middleView_->layer()->setName("StepperDivider");
    middleView_->setContentGravity(ipr::ContentGravity::Resize);
    dividerPillView_ = std::make_shared<View>();
    dividerPillView_->setUserInteractionEnabled(false);
    dividerPillView_->layer()->setName("StepperDividerPill");
    dividerPillView_->layer()->setCornerRadius(dividerPillCornerRadius);
    dividerPillView_->layer()->setCornerCurve(ipr::CornerCurve::Circular);
    dividerPillView_->setBackgroundColor(Color::tertiaryLabel());
    middleView_->addSubview(dividerPillView_);
    addSubview(middleView_);

    leftHighlight_ = std::make_shared<View>();
    leftHighlight_->setUserInteractionEnabled(false);
    leftHighlight_->layer()->setName("StepperLeftHighlight");
    leftHighlight_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    leftHighlight_->layer()->setCornerRadii({capsuleCornerRadius, capsuleCornerRadius, 0.0, 0.0});
    leftHighlight_->setBackgroundColor(segmentHighlightColor());
    leftHighlight_->setAlpha(0.0);
    addSubview(leftHighlight_);

    rightHighlight_ = std::make_shared<View>();
    rightHighlight_->setUserInteractionEnabled(false);
    rightHighlight_->layer()->setName("StepperRightHighlight");
    rightHighlight_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    rightHighlight_->layer()->setCornerRadii({0.0, 0.0, capsuleCornerRadius, capsuleCornerRadius});
    rightHighlight_->setBackgroundColor(segmentHighlightColor());
    rightHighlight_->setAlpha(0.0);
    addSubview(rightHighlight_);

    minusButton_ = std::make_shared<StepperButton>();
    minusButton_->layer()->setName("StepperDecrementButton");
    addSubview(minusButton_);

    plusButton_ = std::make_shared<StepperButton>();
    plusButton_->layer()->setName("StepperIncrementButton");
    addSubview(plusButton_);

    setIncrementImage(nullptr, ControlState::Normal);
    setDecrementImage(nullptr, ControlState::Normal);
    updateButtonEnabled();
    updateElementAlphaAndCornerRadius();
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();
}

void StepperHorizontalVisualElement::setValue(double value) {
    if (value_ == value) {
        return;
    }
    value_ = value;
    updateButtonEnabled();
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();
}

void StepperHorizontalVisualElement::setMinimumValue(double minimumValue) {
    if (minimumValue_ == minimumValue) {
        return;
    }
    minimumValue_ = minimumValue;
    updateButtonEnabled();
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();
}

void StepperHorizontalVisualElement::setMaximumValue(double maximumValue) {
    if (maximumValue_ == maximumValue) {
        return;
    }
    maximumValue_ = maximumValue;
    updateButtonEnabled();
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();
}

void StepperHorizontalVisualElement::setStepValue(double stepValue) {
    if (stepValue == stepValue_) {
        return;
    }
    if (!(stepValue > 0.0)) {
        throw std::invalid_argument("stepValue must be greater than 0");
    }
    stepValue_ = stepValue;
}

void StepperHorizontalVisualElement::setAutorepeat(bool autorepeat) {
    if (autorepeat_ == autorepeat) {
        return;
    }
    autorepeat_ = autorepeat;
    if (!autorepeat_) {
        stopTimer();
    }
}

void StepperHorizontalVisualElement::setWraps(bool wraps) {
    if (wraps_ == wraps) {
        return;
    }
    wraps_ = wraps;
    updateButtonEnabled();
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();
}

void StepperHorizontalVisualElement::setEnabled(bool enabled) {
    enabled_ = enabled;
    if (!enabled) {
        stopTimer();
        if (plusButton_ && plusButton_->isHighlighted()) {
            plusButton_->setHighlighted(false);
        }
        if (minusButton_ && minusButton_->isHighlighted()) {
            minusButton_->setHighlighted(false);
        }
    }
    updateButtonEnabled();
    updateElementAlphaAndCornerRadius();
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();
}

void StepperHorizontalVisualElement::setBackgroundImage(
    std::shared_ptr<const Image> image, ControlState state
) {
    const auto key = normalizedStateKey(state);
    if (image) {
        backgroundImages_[key] = std::move(image);
    } else {
        backgroundImages_.erase(key);
    }
    updateElementAlphaAndCornerRadius();
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();
    setNeedsLayout();
}

std::shared_ptr<const Image> StepperHorizontalVisualElement::backgroundImage(ControlState state) const {
    const auto key = normalizedStateKey(state);
    if (const auto it = backgroundImages_.find(key); it != backgroundImages_.end()) {
        return it->second;
    }
    if (key != 0) {
        if (const auto normal = backgroundImages_.find(0); normal != backgroundImages_.end()) {
            return normal->second;
        }
    }
    return nullptr;
}

void StepperHorizontalVisualElement::setDividerImage(
    std::shared_ptr<const Image> image, ControlState leftState, ControlState rightState
) {
    const DividerKey key{normalizedStateKey(leftState), normalizedStateKey(rightState)};
    if (image) {
        dividerImages_[key] = std::move(image);
    } else {
        dividerImages_.erase(key);
    }
    updateElementAlphaAndCornerRadius();
    updateDividerImageForButtonState();
    setNeedsLayout();
}

std::shared_ptr<const Image>
StepperHorizontalVisualElement::dividerImage(ControlState leftState, ControlState rightState) const {
    const DividerKey key{normalizedStateKey(leftState), normalizedStateKey(rightState)};
    if (const auto it = dividerImages_.find(key); it != dividerImages_.end()) {
        return it->second;
    }
    if (key != DividerKey{0, 0}) {
        if (const auto normal = dividerImages_.find({0, 0}); normal != dividerImages_.end()) {
            return normal->second;
        }
    }
    return nullptr;
}

// Default stepper glyph styling: 17.0 pt Semibold SF Symbol tinted with Color::label when enabled
// and Color::tertiaryLabel when disabled.
void StepperHorizontalVisualElement::applyDefaultSymbolImages(StepperButton &button, const char *symbolName) {
    button.setTintColor(std::nullopt);
    const auto config =
        ImageSymbolConfiguration::withPointSize(defaultStepperSymbolPointSize, ImageSymbolWeight::Semibold);
    const auto base = Image::systemNamed(symbolName, config);
    if (base) {
        button.setImage(base->withTintColor(Color::label()), ControlState::Normal);
        button.setImage(base->withTintColor(Color::tertiaryLabel()), ControlState::Disabled);
    } else {
        button.setImage(nullptr, ControlState::Normal);
        button.setImage(nullptr, ControlState::Disabled);
    }
}

void StepperHorizontalVisualElement::setIncrementImage(
    std::shared_ptr<const Image> image, ControlState state
) {
    const auto key = normalizedStateKey(state);
    if (image) {
        const bool wasDefault = customIncrementImages_.empty();
        customIncrementImages_[key] = image;
        plusButton_->setTintColor(std::nullopt);
        if (wasDefault && key != normalizedStateKey(ControlState::Disabled)) {
            plusButton_->setImage(nullptr, ControlState::Disabled);
        }
        plusButton_->setImage(std::move(image), state);
    } else {
        customIncrementImages_.erase(key);
        if (customIncrementImages_.empty()) {
            applyDefaultSymbolImages(*plusButton_, "plus");
        } else {
            plusButton_->setImage(nullptr, state);
        }
    }
    updateElementAlphaAndCornerRadius();
}

std::shared_ptr<const Image> StepperHorizontalVisualElement::incrementImage(ControlState state) const {
    return plusButton_ ? plusButton_->imageForState(state) : nullptr;
}

void StepperHorizontalVisualElement::setDecrementImage(
    std::shared_ptr<const Image> image, ControlState state
) {
    const auto key = normalizedStateKey(state);
    if (image) {
        const bool wasDefault = customDecrementImages_.empty();
        customDecrementImages_[key] = image;
        minusButton_->setTintColor(std::nullopt);
        if (wasDefault && key != normalizedStateKey(ControlState::Disabled)) {
            minusButton_->setImage(nullptr, ControlState::Disabled);
        }
        minusButton_->setImage(std::move(image), state);
    } else {
        customDecrementImages_.erase(key);
        if (customDecrementImages_.empty()) {
            applyDefaultSymbolImages(*minusButton_, "minus");
        } else {
            minusButton_->setImage(nullptr, state);
        }
    }
    updateElementAlphaAndCornerRadius();
}

std::shared_ptr<const Image> StepperHorizontalVisualElement::decrementImage(ControlState state) const {
    return minusButton_ ? minusButton_->imageForState(state) : nullptr;
}

ipr::Size StepperHorizontalVisualElement::sizeThatFitsForControl(ipr::Size) const {
    return initialSize();
}

bool StepperHorizontalVisualElement::pointMostlyInside(ipr::Point point, const Event *) const {
    const auto area = bounds();
    const double minX = area.origin.x - mostlyInsideOutset;
    const double minY = area.origin.y - mostlyInsideOutset;
    const double maxX = area.origin.x + area.size.width + mostlyInsideOutset;
    const double maxY = area.origin.y + area.size.height + mostlyInsideOutset;
    if (point.x >= minX && point.x < maxX && point.y >= minY && point.y < maxY) {
        return true;
    }
    return pointInside(point);
}

std::shared_ptr<View> StepperHorizontalVisualElement::hitTest(ipr::Point point) {
    if (View::hitTest(point)) {
        return shared_from_this();
    }
    return nullptr;
}

void StepperHorizontalVisualElement::updateButtonEnabled() {
    if (!plusButton_ || !minusButton_) {
        return;
    }
    const bool plusEnabled = enabled_ && (wraps_ || value_ < maximumValue_);
    if (!plusEnabled && plusButton_->isHighlighted()) {
        plusButton_->setHighlighted(false);
    }
    plusButton_->setEnabled(plusEnabled);

    const bool minusEnabled = enabled_ && (wraps_ || value_ > minimumValue_);
    if (!minusEnabled && minusButton_->isHighlighted()) {
        minusButton_->setHighlighted(false);
    }
    minusButton_->setEnabled(minusEnabled);

    if (!plusButton_->isHighlighted() && !minusButton_->isHighlighted()) {
        stopTimer();
    }
}

double StepperHorizontalVisualElement::dividerWidth() const {
    if (const auto customNormal = dividerImage(ControlState::Normal, ControlState::Normal)) {
        return customNormal->size().width;
    }
    return defaultDividerWidth;
}

const std::shared_ptr<StepperButton> &StepperHorizontalVisualElement::leftOrderedButton() const {
    return shouldReverseLayoutDirection() ? plusButton_ : minusButton_;
}

const std::shared_ptr<StepperButton> &StepperHorizontalVisualElement::rightOrderedButton() const {
    return shouldReverseLayoutDirection() ? minusButton_ : plusButton_;
}

std::shared_ptr<StepperButton> StepperHorizontalVisualElement::buttonAtPoint(ipr::Point point) const {
    if (!pointMostlyInside(point, nullptr)) {
        return nullptr;
    }
    const auto area = bounds();
    const double midpointX = area.origin.x + area.size.width * 0.5;
    return point.x < midpointX ? leftOrderedButton() : rightOrderedButton();
}

ControlState StepperHorizontalVisualElement::segmentStateForButton(const StepperButton &button) const {
    if (!enabled_ || !button.isEnabled()) {
        return ControlState::Disabled;
    }
    if (button.isHighlighted()) {
        return ControlState::Highlighted;
    }
    return ControlState::Normal;
}

ipr::Rect StepperHorizontalVisualElement::leftHighlightFrame() const {
    const auto size = sizeThatFitsForControl(bounds().size);
    const double divW = dividerWidth();
    const double leftW = (size.width - divW) * 0.5;
    return {0.0, 0.0, leftW + highlightCenterOverlap, size.height};
}

ipr::Rect StepperHorizontalVisualElement::leftHighlightInsetFrame() const {
    const auto frame = leftHighlightFrame();
    return {
        frame.origin.x + highlightRestingInset,
        frame.origin.y + highlightRestingInset,
        std::max(0.0, frame.size.width - 2.0 * highlightRestingInset),
        std::max(0.0, frame.size.height - 2.0 * highlightRestingInset)
    };
}

ipr::Rect StepperHorizontalVisualElement::rightHighlightFrame() const {
    const auto size = sizeThatFitsForControl(bounds().size);
    const double divW = dividerWidth();
    const double leftW = (size.width - divW) * 0.5;
    const double rightX = leftW + divW;
    const double rightW = size.width - leftW - divW;
    return {rightX - highlightCenterOverlap, 0.0, rightW + highlightCenterOverlap, size.height};
}

ipr::Rect StepperHorizontalVisualElement::rightHighlightInsetFrame() const {
    const auto frame = rightHighlightFrame();
    return {
        frame.origin.x + highlightRestingInset,
        frame.origin.y + highlightRestingInset,
        std::max(0.0, frame.size.width - 2.0 * highlightRestingInset),
        std::max(0.0, frame.size.height - 2.0 * highlightRestingInset)
    };
}

void StepperHorizontalVisualElement::applyHighlightPresentation(
    View &highlightView, const HighlightAnimationState &state, bool onRight
) {
    const auto full = onRight ? rightHighlightFrame() : leftHighlightFrame();
    const double inset = highlightRestingInset * state.insetProgress;
    const ipr::Rect currentFrame{
        full.origin.x + inset,
        full.origin.y + inset,
        std::max(0.0, full.size.width - 2.0 * inset),
        std::max(0.0, full.size.height - 2.0 * inset)
    };
    const double clampedAlpha = std::clamp(state.alpha, 0.0, 1.0);
    View::performWithoutAnimation([&] {
        highlightView.setFrame(currentFrame);
        highlightView.setAlpha(clampedAlpha);
        syncDividerPillAlpha();
    });
}

void StepperHorizontalVisualElement::syncDividerPillAlpha() {
    if (!dividerPillView_) {
        return;
    }
    const double highlightOcclusion =
        std::clamp(std::max(leftHighlightState_.alpha, rightHighlightState_.alpha), 0.0, 1.0);
    dividerPillView_->setAlpha(1.0 - highlightOcclusion);
}

void StepperHorizontalVisualElement::updateElementAlphaAndCornerRadius() {
    const double radius = hasCustomBackgroundImages() ? customBackgroundCornerRadius : capsuleCornerRadius;
    layer()->setCornerRadius(radius);
    if (leftHighlight_) {
        leftHighlight_->layer()->setCornerRadii({radius, radius, 0.0, 0.0});
    }
    if (rightHighlight_) {
        rightHighlight_->layer()->setCornerRadii({0.0, 0.0, radius, radius});
    }
    if (enabled_) {
        setAlpha(1.0);
    } else if (hasCustomImages()) {
        setAlpha(disabledElementAlpha);
    } else {
        setAlpha(1.0);
    }
}

void StepperHorizontalVisualElement::updateHighlight(
    View &highlightView, HighlightAnimationState &state, const StepperButton &button, bool onRight
) {
    if (hasCustomBackgroundImages()) {
        state = {};
        applyHighlightPresentation(highlightView, state, onRight);
        return;
    }

    const bool targetHighlighted = enabled_ && button.isHighlighted();
    if (targetHighlighted && !state.highlighted) {
        if (!state.animating && state.alpha <= 0.0) {
            state.insetProgress = 1.0;
            state.insetVelocity = 0.0;
        }
        state.highlighted = true;
        state.releaseDelay = 0.0;
        state.alphaVelocity = 0.0;
        if (!animationTimestamp_) {
            if (const auto dispatcher = EventDispatcher::eventDispatcherForView(*this)) {
                animationTimestamp_ = dispatcher->currentTime();
            }
        }
        state.animating = true;
        applyHighlightPresentation(highlightView, state, onRight);
        setNeedsAnimationUpdate();
    } else if (!targetHighlighted && state.highlighted) {
        state.highlighted = false;
        state.alphaVelocity = 0.0;
        if (state.alpha <= highlightSettlingEpsilon) {
            state.alpha = 0.0;
            state.insetProgress = 1.0;
            state.insetVelocity = 0.0;
            state.releaseDelay = 0.0;
            state.animating = false;
            applyHighlightPresentation(highlightView, state, onRight);
        } else {
            state.releaseDelay = highlightOpacitySettlingDuration() * highlightReleaseDelayFactor;
            if (!animationTimestamp_) {
                if (const auto dispatcher = EventDispatcher::eventDispatcherForView(*this)) {
                    animationTimestamp_ = dispatcher->currentTime();
                }
            }
            state.animating = true;
            setNeedsAnimationUpdate();
        }
    }
}

bool StepperHorizontalVisualElement::advanceHighlightState(HighlightAnimationState &state, double dt) {
    if (!state.animating) {
        return false;
    }
    if (state.highlighted) {
        highlightOpacitySpring().update(state.alpha, state.alphaVelocity, 1.0, dt);
        highlightSizeSpring().update(state.insetProgress, state.insetVelocity, 0.0, dt);
        const bool opacitySettled = std::abs(state.alpha - 1.0) <= highlightSettlingEpsilon &&
                                    std::abs(state.alphaVelocity) <= highlightSettlingEpsilon;
        const bool sizeSettled = std::abs(state.insetProgress) <= highlightSettlingEpsilon &&
                                 std::abs(state.insetVelocity) <= highlightSettlingEpsilon;
        if (opacitySettled && sizeSettled) {
            state.alpha = 1.0;
            state.alphaVelocity = 0.0;
            state.insetProgress = 0.0;
            state.insetVelocity = 0.0;
            state.animating = false;
            return false;
        }
        return true;
    }

    highlightSizeSpring().update(state.insetProgress, state.insetVelocity, 0.0, dt);
    const double delayConsumed = std::min(dt, state.releaseDelay);
    state.releaseDelay -= delayConsumed;
    const double fadeDt = dt - delayConsumed;
    if (fadeDt > 0.0) {
        highlightOpacitySpring().update(state.alpha, state.alphaVelocity, 0.0, fadeDt);
    }
    const bool opacitySettled = state.releaseDelay <= 0.0 &&
                                std::abs(state.alpha) <= highlightSettlingEpsilon &&
                                std::abs(state.alphaVelocity) <= highlightSettlingEpsilon;
    if (opacitySettled) {
        state.alpha = 0.0;
        state.alphaVelocity = 0.0;
        state.insetProgress = 1.0;
        state.insetVelocity = 0.0;
        state.animating = false;
        return false;
    }
    return true;
}

void StepperHorizontalVisualElement::updateBackgroundForButtonState() {
    if (!leftBackground_ || !rightBackground_ || !plusButton_ || !minusButton_) {
        return;
    }
    const auto &leftButton = leftOrderedButton();
    const auto &rightButton = rightOrderedButton();

    if (hasCustomBackgroundImages()) {
        setBackgroundColor(Color::clear());
        leftBackground_->setBackgroundColor(Color::clear());
        rightBackground_->setBackgroundColor(Color::clear());
        leftBackground_->setImage(backgroundImage(segmentStateForButton(*leftButton)));
        rightBackground_->setImage(backgroundImage(segmentStateForButton(*rightButton)));
    } else {
        setBackgroundColor(capsuleFillColor());
        leftBackground_->setImage(nullptr);
        rightBackground_->setImage(nullptr);
        leftBackground_->setBackgroundColor(Color::clear());
        rightBackground_->setBackgroundColor(Color::clear());
    }

    updateHighlight(*leftHighlight_, leftHighlightState_, *leftButton, false);
    updateHighlight(*rightHighlight_, rightHighlightState_, *rightButton, true);
}

void StepperHorizontalVisualElement::updateDividerImageForButtonState() {
    if (!middleView_ || !dividerPillView_ || !plusButton_ || !minusButton_) {
        return;
    }
    const auto leftState = segmentStateForButton(*leftOrderedButton());
    const auto rightState = segmentStateForButton(*rightOrderedButton());
    if (const auto customDivider = dividerImage(leftState, rightState)) {
        middleView_->setBackgroundColor(Color::clear());
        dividerPillView_->setHidden(true);
        middleView_->setImage(customDivider);
    } else {
        middleView_->setImage(nullptr);
        middleView_->setBackgroundColor(Color::clear());
        dividerPillView_->setHidden(false);
        syncDividerPillAlpha();
    }
}

void StepperHorizontalVisualElement::layoutSubviews() {
    const auto size = sizeThatFitsForControl(bounds().size);
    const double w = size.width;
    const double h = size.height;
    const double divW = dividerWidth();
    const double leftW = (w - divW) * 0.5;
    const double rightX = leftW + divW;
    const double rightW = w - leftW - divW;

    leftBackground_->setFrame({0.0, 0.0, leftW, h});
    middleView_->setFrame({leftW, 0.0, divW, h});
    dividerPillView_->setFrame({0.0, dividerPillInsetY, divW, std::max(0.0, h - 2.0 * dividerPillInsetY)});
    rightBackground_->setFrame({rightX, 0.0, rightW, h});

    const auto &leftButton = leftOrderedButton();
    const auto &rightButton = rightOrderedButton();
    leftButton->setLeft(true);
    rightButton->setLeft(false);
    leftButton->setFrame({0.0, 0.0, leftW, h});
    rightButton->setFrame({rightX, 0.0, rightW, h});

    updateBackgroundForButtonState();
    updateDividerImageForButtonState();
    applyHighlightPresentation(*leftHighlight_, leftHighlightState_, false);
    applyHighlightPresentation(*rightHighlight_, rightHighlightState_, true);
}

void StepperHorizontalVisualElement::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (previous.layoutDirection != traitCollection().layoutDirection ||
        previous.displayScale != traitCollection().displayScale ||
        previous.hasDifferentColorAppearance(traitCollection())) {
        setNeedsLayout();
    }
}

bool StepperHorizontalVisualElement::advanceAnimations(double timestamp) {
    if (!std::isfinite(timestamp)) {
        return leftHighlightState_.animating || rightHighlightState_.animating;
    }
    if (animationTimestamp_ && timestamp < *animationTimestamp_) {
        return leftHighlightState_.animating || rightHighlightState_.animating;
    }
    const double dt = animationTimestamp_ ? (timestamp - *animationTimestamp_) : 0.0;
    animationTimestamp_ = timestamp;

    const bool leftPending = advanceHighlightState(leftHighlightState_, dt);
    const bool rightPending = advanceHighlightState(rightHighlightState_, dt);
    applyHighlightPresentation(*leftHighlight_, leftHighlightState_, false);
    applyHighlightPresentation(*rightHighlight_, rightHighlightState_, true);

    const bool pending = leftPending || rightPending;
    if (!pending) {
        animationTimestamp_.reset();
    }
    return pending;
}

bool StepperHorizontalVisualElement::beginTracking(const std::shared_ptr<Touch> &touch, const Event &) {
    const auto lifetime = shared_from_this();
    stopTimer();
    repeatCount_ = 0;
    didStepDuringTracking_ = false;

    const auto point = touch->locationInView(lifetime);
    if (!point) {
        return false;
    }
    const auto targetButton = buttonAtPoint(*point);
    plusButton_->setHighlighted(targetButton == plusButton_ && plusButton_->isEnabled());
    minusButton_->setHighlighted(targetButton == minusButton_ && minusButton_->isEnabled());
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();

    if (autorepeat_ && targetButton && targetButton->isEnabled()) {
        startTimer();
    }
    return true;
}

bool StepperHorizontalVisualElement::continueTracking(const std::shared_ptr<Touch> &touch, const Event &) {
    const auto lifetime = shared_from_this();
    const auto point = touch->locationInView(lifetime);
    const auto targetButton = point ? buttonAtPoint(*point) : nullptr;
    const bool plusActive = targetButton == plusButton_ && plusButton_->isEnabled();
    const bool minusActive = targetButton == minusButton_ && minusButton_->isEnabled();
    const bool changed =
        (plusButton_->isHighlighted() != plusActive) || (minusButton_->isHighlighted() != minusActive);

    if (changed) {
        plusButton_->setHighlighted(plusActive);
        minusButton_->setHighlighted(minusActive);
        updateBackgroundForButtonState();
        updateDividerImageForButtonState();
        stopTimer();
        if (autorepeat_ && (plusActive || minusActive)) {
            startTimer();
        }
    }
    return true;
}

void StepperHorizontalVisualElement::endTracking(const std::shared_ptr<Touch> &touch, const Event &) {
    const auto lifetime = shared_from_this();
    stopTimer();

    const auto point = touch->locationInView(lifetime);
    const auto targetButton = point ? buttonAtPoint(*point) : nullptr;
    if (repeatCount_ == 0 && targetButton && targetButton->isEnabled()) {
        applyStep(targetButton == plusButton_);
    }

    const bool shouldEmitDeferredChange = !continuous_ && didStepDuringTracking_;
    didStepDuringTracking_ = false;
    repeatCount_ = 0;

    plusButton_->setHighlighted(false);
    minusButton_->setHighlighted(false);
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();

    if (shouldEmitDeferredChange) {
        if (const auto stepper = stepperControl_.lock()) {
            stepper->visualElementSendValueChangedEvent(*this);
        }
    }
}

void StepperHorizontalVisualElement::cancelTracking(const Event *) {
    const auto lifetime = shared_from_this();
    stopTimer();
    didStepDuringTracking_ = false;
    repeatCount_ = 0;

    if (plusButton_) {
        plusButton_->setHighlighted(false);
    }
    if (minusButton_) {
        minusButton_->setHighlighted(false);
    }
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();
}

void StepperHorizontalVisualElement::startTimer() {
    stopTimer();
    repeatCount_ = 0;
    scheduleTimer(tierOneRepeatDelay);
}

void StepperHorizontalVisualElement::scheduleTimer(double delay) {
    const auto dispatcher = EventDispatcher::eventDispatcherForView(*this);
    if (!dispatcher) {
        return;
    }
    const std::weak_ptr<StepperHorizontalVisualElement> weakSelf =
        std::static_pointer_cast<StepperHorizontalVisualElement>(shared_from_this());
    auto timer = Timer::create(delay, false, [weakSelf](Timer &) {
        if (const auto self = weakSelf.lock()) {
            self->updateCount();
        }
    });
    repeatTimer_ = timer;
    dispatcher->addTimer(timer);
}

void StepperHorizontalVisualElement::stopTimer() {
    if (!repeatTimer_) {
        return;
    }
    const auto timer = std::move(repeatTimer_);
    timer->invalidate();
}

void StepperHorizontalVisualElement::updateCount() {
    const auto lifetime = shared_from_this();
    repeatTimer_.reset();

    if (!enabled_) {
        return;
    }
    const bool incrementing = plusButton_ && plusButton_->isHighlighted() && plusButton_->isEnabled();
    const bool decrementing = minusButton_ && minusButton_->isHighlighted() && minusButton_->isEnabled();
    if (!incrementing && !decrementing) {
        return;
    }

    const int previousCount = repeatCount_;
    repeatCount_ = previousCount + 1;
    applyStep(incrementing);

    const bool stillActive = enabled_ && autorepeat_ &&
                             ((plusButton_ && plusButton_->isHighlighted() && plusButton_->isEnabled()) ||
                              (minusButton_ && minusButton_->isHighlighted() && minusButton_->isEnabled()));
    if (!stillActive) {
        return;
    }

    double nextDelay = tierThreeRepeatDelay;
    if (previousCount <= 3) {
        nextDelay = tierOneRepeatDelay;
    } else if (previousCount <= 18) {
        nextDelay = tierTwoRepeatDelay;
    }
    scheduleTimer(nextDelay);
}

void StepperHorizontalVisualElement::applyStep(bool incrementing) {
    double next = value_ + (incrementing ? stepValue_ : -stepValue_);
    if (wraps_) {
        if (next > maximumValue_) {
            next = minimumValue_;
        } else if (next < minimumValue_) {
            next = maximumValue_;
        }
    } else {
        next = std::clamp(next, minimumValue_, maximumValue_);
    }

    if (next == value_) {
        return;
    }
    value_ = next;
    didStepDuringTracking_ = true;
    updateButtonEnabled();
    updateBackgroundForButtonState();
    updateDividerImageForButtonState();

    if (const auto stepper = stepperControl_.lock()) {
        stepper->visualElementDidSetValue(*this);
        if (continuous_) {
            stepper->visualElementSendValueChangedEvent(*this);
        }
    }
}

void StepperHorizontalVisualElement::didMoveFromWindow(
    const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
) {
    View::didMoveFromWindow(fromWindow, toWindow);
    if (!toWindow) {
        stopTimer();
        animationTimestamp_.reset();
        leftHighlightState_ = {};
        rightHighlightState_ = {};
        if (leftHighlight_) {
            applyHighlightPresentation(*leftHighlight_, leftHighlightState_, false);
        }
        if (rightHighlight_) {
            applyHighlightPresentation(*rightHighlight_, rightHighlightState_, true);
        }
    }
}

} // namespace uiui::detail
