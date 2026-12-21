//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/Stepper/Stepper.h"
#include "Source/Views/Stepper/Internal/StepperHorizontalVisualElement.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace uiui {
namespace {

uint64_t normalizedStateKey(ControlState state) {
    const auto value = static_cast<uint64_t>(state);
    return (value & 3) == 3 ? value & ~uint64_t{2} : value;
}

} // namespace

Stepper::Stepper() {
    layer()->setName("Stepper");
    const auto size = detail::StepperHorizontalVisualElement::initialSize();
    layer()->setBounds({0.0, 0.0, size.width, size.height});
    layer()->setPosition({size.width * 0.5, size.height * 0.5});
    setNeedsLayout();
}

Stepper::~Stepper() {
    if (visualElement_) {
        visualElement_->stopTimer();
    }
}

void Stepper::ensureVisualElement() {
    if (visualElement_) {
        return;
    }
    visualElement_ = detail::StepperHorizontalVisualElement::create();
    visualElement_->setStepperControl(std::static_pointer_cast<Stepper>(shared_from_this()));
    addSubview(visualElement_);
    visualElement_->setMinimumValue(minimumValue_);
    visualElement_->setMaximumValue(maximumValue_);
    visualElement_->setValue(value_);
    visualElement_->setStepValue(stepValue_);
    visualElement_->setContinuous(continuous_);
    visualElement_->setAutorepeat(autorepeat_);
    visualElement_->setWraps(wraps_);
    visualElement_->setEnabled(isEnabled());
    visualElement_->setSemanticContentAttribute(semanticContentAttribute());

    for (const auto &[stateKey, image] : backgroundImages_) {
        visualElement_->setBackgroundImage(image, static_cast<ControlState>(stateKey));
    }
    for (const auto &[dividerKey, image] : dividerImages_) {
        visualElement_->setDividerImage(
            image, static_cast<ControlState>(dividerKey.first), static_cast<ControlState>(dividerKey.second)
        );
    }
    for (const auto &[stateKey, image] : incrementImages_) {
        visualElement_->setIncrementImage(image, static_cast<ControlState>(stateKey));
    }
    for (const auto &[stateKey, image] : decrementImages_) {
        visualElement_->setDecrementImage(image, static_cast<ControlState>(stateKey));
    }
}

void Stepper::setValue(double value) {
    if (value < minimumValue_) {
        value = minimumValue_;
    }
    if (value >= maximumValue_) {
        value = maximumValue_;
    }
    if (value == value_) {
        return;
    }
    value_ = value;
    if (visualElement_) {
        visualElement_->setValue(value);
    }
}

void Stepper::setMinimumValue(double minimumValue) {
    if (minimumValue == minimumValue_) {
        return;
    }
    if (minimumValue > maximumValue_) {
        setMaximumValue(minimumValue);
    }
    minimumValue_ = minimumValue;
    setValue(std::fmax(value_, minimumValue));
    if (visualElement_) {
        visualElement_->setMinimumValue(minimumValue);
    }
}

void Stepper::setMaximumValue(double maximumValue) {
    if (maximumValue == maximumValue_) {
        return;
    }
    if (maximumValue < minimumValue_) {
        setMinimumValue(maximumValue);
    }
    maximumValue_ = maximumValue;
    setValue(std::fmin(value_, maximumValue));
    if (visualElement_) {
        visualElement_->setMaximumValue(maximumValue);
    }
}

void Stepper::setStepValue(double stepValue) {
    if (stepValue == stepValue_) {
        return;
    }
    if (!(stepValue > 0.0)) {
        throw std::invalid_argument("stepValue must be greater than 0");
    }
    stepValue_ = stepValue;
    if (visualElement_) {
        visualElement_->setStepValue(stepValue);
    }
}

void Stepper::setContinuous(bool continuous) {
    if (continuous_ == continuous) {
        return;
    }
    continuous_ = continuous;
    if (visualElement_) {
        visualElement_->setContinuous(continuous);
    }
}

void Stepper::setAutorepeat(bool autorepeat) {
    if (autorepeat_ == autorepeat) {
        return;
    }
    autorepeat_ = autorepeat;
    if (visualElement_) {
        visualElement_->setAutorepeat(autorepeat);
    }
}

void Stepper::setWraps(bool wraps) {
    if (wraps_ == wraps) {
        return;
    }
    wraps_ = wraps;
    if (visualElement_) {
        visualElement_->setWraps(wraps);
    }
}

void Stepper::setBackgroundImage(std::shared_ptr<const Image> image, ControlState state) {
    const auto key = normalizedStateKey(state);
    if (image) {
        backgroundImages_[key] = image;
    } else {
        backgroundImages_.erase(key);
    }
    ensureVisualElement();
    visualElement_->setBackgroundImage(std::move(image), state);
}

std::shared_ptr<const Image> Stepper::backgroundImage(ControlState state) const {
    const_cast<Stepper *>(this)->ensureVisualElement();
    return visualElement_->backgroundImage(state);
}

void Stepper::setDividerImage(
    std::shared_ptr<const Image> image, ControlState leftState, ControlState rightState
) {
    const DividerKey key{normalizedStateKey(leftState), normalizedStateKey(rightState)};
    if (image) {
        dividerImages_[key] = image;
    } else {
        dividerImages_.erase(key);
    }
    ensureVisualElement();
    visualElement_->setDividerImage(std::move(image), leftState, rightState);
}

std::shared_ptr<const Image> Stepper::dividerImage(ControlState leftState, ControlState rightState) const {
    const_cast<Stepper *>(this)->ensureVisualElement();
    return visualElement_->dividerImage(leftState, rightState);
}

void Stepper::setIncrementImage(std::shared_ptr<const Image> image, ControlState state) {
    const auto key = normalizedStateKey(state);
    if (image) {
        incrementImages_[key] = image;
    } else {
        incrementImages_.erase(key);
    }
    ensureVisualElement();
    visualElement_->setIncrementImage(std::move(image), state);
}

std::shared_ptr<const Image> Stepper::incrementImage(ControlState state) const {
    const_cast<Stepper *>(this)->ensureVisualElement();
    return visualElement_->incrementImage(state);
}

void Stepper::setDecrementImage(std::shared_ptr<const Image> image, ControlState state) {
    const auto key = normalizedStateKey(state);
    if (image) {
        decrementImages_[key] = image;
    } else {
        decrementImages_.erase(key);
    }
    ensureVisualElement();
    visualElement_->setDecrementImage(std::move(image), state);
}

std::shared_ptr<const Image> Stepper::decrementImage(ControlState state) const {
    const_cast<Stepper *>(this)->ensureVisualElement();
    return visualElement_->decrementImage(state);
}

void Stepper::setFrame(ipr::Rect frame) {
    const auto fitted = sizeThatFits(frame.size);
    Control::setFrame({frame.origin.x, frame.origin.y, fitted.width, fitted.height});
}

ipr::Size Stepper::sizeThatFits(ipr::Size availableSize) const {
    if (visualElement_) {
        return visualElement_->sizeThatFitsForControl(availableSize);
    }
    return detail::StepperHorizontalVisualElement::initialSize();
}

std::shared_ptr<View> Stepper::hitTest(ipr::Point point) {
    auto hit = Control::hitTest(point);
    if (hit && visualElement_ && hit == visualElement_) {
        return shared_from_this();
    }
    return hit;
}

bool Stepper::pointMostlyInside(ipr::Point point, const Event *event) const {
    if (visualElement_) {
        if (const auto local = convertPointToView(point, visualElement_)) {
            return visualElement_->pointMostlyInside(*local, event);
        }
    }
    return Control::pointMostlyInside(point, event);
}

void Stepper::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    Control::setSemanticContentAttribute(attribute);
    if (visualElement_) {
        visualElement_->setSemanticContentAttribute(attribute);
    }
}

void Stepper::didMoveFromWindow(
    const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
) {
    Control::didMoveFromWindow(fromWindow, toWindow);
    if (!toWindow && visualElement_) {
        visualElement_->stopTimer();
    }
}

void Stepper::layoutSubviews() {
    ensureVisualElement();
    visualElement_->setFrame(bounds());
}

void Stepper::stateDidChange() {
    Control::stateDidChange();
    if (visualElement_ && visualElement_->isEnabled() != isEnabled()) {
        visualElement_->setEnabled(isEnabled());
    }
}

bool Stepper::beginTracking(const std::shared_ptr<Touch> &touch, const Event &event) {
    ensureVisualElement();
    layoutIfNeeded();
    return visualElement_->beginTracking(touch, event);
}

bool Stepper::continueTracking(const std::shared_ptr<Touch> &touch, const Event &event) {
    ensureVisualElement();
    return visualElement_->continueTracking(touch, event);
}

void Stepper::endTracking(const std::shared_ptr<Touch> &touch, const Event &event) {
    ensureVisualElement();
    visualElement_->endTracking(touch, event);
}

void Stepper::cancelTracking(const Event *event) {
    if (visualElement_) {
        visualElement_->cancelTracking(event);
    }
    Control::cancelTracking(event);
}

void Stepper::visualElementDidSetValue(detail::StepperHorizontalVisualElement &visualElement) {
    value_ = visualElement.value();
}

void Stepper::visualElementSendValueChangedEvent(detail::StepperHorizontalVisualElement &) {
    emitValueChanged();
}

void Stepper::emitValueChanged() {
    sendActionsForControlEvents(ControlEvent::ValueChanged);
}

} // namespace uiui
