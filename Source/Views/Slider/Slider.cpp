//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/Slider/Slider.h"
#include "Source/Views/Slider/Internal/SliderDataModel.h"
#include "Source/Views/Slider/Internal/SliderGlassVisualElement.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace uiui {
namespace {
constexpr ipr::Size defaultSliderSize{100.0, 34.0};
constexpr ipr::Size defaultRestingThumbSize{37.0, 24.0};
constexpr double minimumControlHeight = 34.0;
constexpr double defaultTrackHeight = 6.0;
constexpr double thumblessTrackHeight = 7.0;
constexpr double valueImageSpacing = 11.0;
} // namespace

Slider::Slider() : data_(std::make_shared<detail::SliderDataModel>()) {
    layer()->setName("Slider");
    layer()->setBounds({0.0, 0.0, defaultSliderSize.width, defaultSliderSize.height});
    layer()->setPosition({defaultSliderSize.width * 0.5, defaultSliderSize.height * 0.5});
}

Slider::~Slider() = default;

void Slider::ensureVisualElement() {
    if (visualElement_ || !weak_from_this().lock()) {
        return;
    }
    visualElement_ = detail::SliderGlassVisualElement::create();
    visualElement_->setSemanticContentAttribute(semanticContentAttribute());
    visualElement_->setFrame(bounds());
    addSubview(visualElement_);
    visualElement_->attach(std::static_pointer_cast<Slider>(shared_from_this()), data_);
    visualElement_->setEnabled(isEnabled());
}

bool Slider::layoutsRightToLeft() const {
    return effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
}

float Slider::value() const {
    return data_->value();
}

void Slider::setValue(float value) {
    setValue(value, false);
}

void Slider::setValue(float value, bool animated) {
    ensureVisualElement();
    data_->setValue(value);
    if (visualElement_) {
        visualElement_->setValue(data_->value(), animated);
    }
}

float Slider::minimumValue() const {
    return data_->minimumValue();
}

void Slider::setMinimumValue(float minimumValue) {
    ensureVisualElement();
    if (data_->setMinimumValue(minimumValue) && visualElement_) {
        visualElement_->didSetValues();
    }
}

float Slider::maximumValue() const {
    return data_->maximumValue();
}

void Slider::setMaximumValue(float maximumValue) {
    ensureVisualElement();
    if (data_->setMaximumValue(maximumValue) && visualElement_) {
        visualElement_->didSetValues();
    }
}

bool Slider::isContinuous() const {
    return data_->isContinuous();
}

void Slider::setContinuous(bool continuous) {
    data_->setContinuous(continuous);
}

SliderStyle Slider::sliderStyle() const {
    if (static_cast<uint8_t>(sliderStyle_) >= 100) {
        return SliderStyle::Default;
    }
    return sliderStyle_;
}

void Slider::setSliderStyle(SliderStyle style) {
    if (static_cast<uint8_t>(style) > 99) {
        return;
    }
    ensureVisualElement();
    if (sliderStyle_ == style) {
        return;
    }
    sliderStyle_ = style;
    if (visualElement_) {
        visualElement_->didUpdateSliderStyle();
    }
    setNeedsLayout();
}

const std::optional<Color> &Slider::minimumTrackTintColor() const {
    return data_->minimumTrackTintColor();
}

void Slider::setMinimumTrackTintColor(std::optional<Color> color) {
    ensureVisualElement();
    if (data_->minimumTrackTintColor() == color) {
        return;
    }
    data_->setMinimumTrackTintColor(std::move(color));
    if (visualElement_) {
        visualElement_->didSetMinimumTrackTintColor();
    }
}

const std::optional<Color> &Slider::maximumTrackTintColor() const {
    return data_->maximumTrackTintColor();
}

void Slider::setMaximumTrackTintColor(std::optional<Color> color) {
    ensureVisualElement();
    if (data_->maximumTrackTintColor() == color) {
        return;
    }
    data_->setMaximumTrackTintColor(std::move(color));
    if (visualElement_) {
        visualElement_->didSetMaximumTrackTintColor();
    }
}

const std::optional<Color> &Slider::thumbTintColor() const {
    return data_->thumbTintColor();
}

void Slider::setThumbTintColor(std::optional<Color> color) {
    ensureVisualElement();
    if (data_->thumbTintColor() == color) {
        return;
    }
    data_->clearAllThumbImages();
    data_->setThumbTintColor(std::move(color));
    if (visualElement_) {
        visualElement_->didSetThumbTintColor();
    }
    setNeedsLayout();
}

std::shared_ptr<const Image> Slider::minimumValueImage() const {
    return data_->minimumValueImage();
}

void Slider::setMinimumValueImage(std::shared_ptr<const Image> image) {
    ensureVisualElement();
    if (data_->minimumValueImage() == image) {
        return;
    }
    data_->setMinimumValueImage(std::move(image));
    if (visualElement_) {
        visualElement_->didSetMinimumValueImage();
    }
    setNeedsLayout();
}

std::shared_ptr<const Image> Slider::maximumValueImage() const {
    return data_->maximumValueImage();
}

void Slider::setMaximumValueImage(std::shared_ptr<const Image> image) {
    ensureVisualElement();
    if (data_->maximumValueImage() == image) {
        return;
    }
    data_->setMaximumValueImage(std::move(image));
    if (visualElement_) {
        visualElement_->didSetMaximumValueImage();
    }
    setNeedsLayout();
}

std::shared_ptr<const Image> Slider::thumbImage(ControlState state) const {
    return data_->thumbImage(state);
}

void Slider::setThumbImage(std::shared_ptr<const Image> image, ControlState state) {
    ensureVisualElement();
    data_->setThumbTintColor(std::nullopt);
    data_->setThumbImage(std::move(image), state);
    if (visualElement_) {
        visualElement_->didSetThumbImageForState(state);
    }
    setNeedsLayout();
}

std::shared_ptr<const Image> Slider::currentThumbImage() const {
    const_cast<Slider *>(this)->ensureVisualElement();
    if (visualElement_) {
        return visualElement_->currentThumbImage();
    }
    return data_->thumbImage(ControlState::Normal);
}

ipr::Rect Slider::minimumValueImageRectForBounds(ipr::Rect bounds) const {
    const auto &image = data_->minimumValueImage();
    if (!image) {
        return {};
    }
    const ipr::Size size = image->size();
    const bool isRTL = layoutsRightToLeft();
    const double x = isRTL ? (bounds.origin.x + bounds.size.width - size.width) : bounds.origin.x;
    const double y = bounds.origin.y + (bounds.size.height - size.height) * 0.5;
    return {x, y, size.width, size.height};
}

ipr::Rect Slider::maximumValueImageRectForBounds(ipr::Rect bounds) const {
    const auto &image = data_->maximumValueImage();
    if (!image) {
        return {};
    }
    const ipr::Size size = image->size();
    const bool isRTL = layoutsRightToLeft();
    const double x = isRTL ? bounds.origin.x : (bounds.origin.x + bounds.size.width - size.width);
    const double y = bounds.origin.y + (bounds.size.height - size.height) * 0.5;
    return {x, y, size.width, size.height};
}

ipr::Rect Slider::trackRectForBounds(ipr::Rect bounds) const {
    const bool isRTL = layoutsRightToLeft();
    double x = bounds.origin.x;
    double w = bounds.size.width;
    const double h = (sliderStyle() == SliderStyle::Thumbless) ? thumblessTrackHeight : defaultTrackHeight;
    const double y = bounds.origin.y + (bounds.size.height - h) * 0.5;

    const ipr::Rect minRect = minimumValueImageRectForBounds(bounds);
    if (minRect.size.width > 0.0) {
        w -= minRect.size.width + valueImageSpacing;
        if (!isRTL) {
            x += minRect.size.width + valueImageSpacing;
        }
    }

    const ipr::Rect maxRect = maximumValueImageRectForBounds(bounds);
    if (maxRect.size.width > 0.0) {
        w -= maxRect.size.width + valueImageSpacing;
        if (isRTL) {
            x += maxRect.size.width + valueImageSpacing;
        }
    }

    return {x, y, std::max(0.0, w), h};
}

ipr::Rect Slider::thumbRectForBounds(ipr::Rect, ipr::Rect trackRect, float value) const {
    const auto customThumb = data_->thumbImage(ControlState::Normal);
    const ipr::Size thumbSize = customThumb ? customThumb->size() : defaultRestingThumbSize;

    const float span = data_->maximumValue() - data_->minimumValue();
    float t = span > 0.0f ? (value - data_->minimumValue()) / span : 0.0f;
    if (layoutsRightToLeft()) {
        t = 1.0f - t;
    }

    const double rawX =
        trackRect.origin.x + (trackRect.size.width - thumbSize.width) * static_cast<double>(t);
    const double rawY = trackRect.origin.y + (trackRect.size.height - thumbSize.height) * 0.5;

    const bool interactive = visualElement_ && visualElement_->isInteractivelyChanging();
    const double x = interactive ? rawX : std::round(rawX);
    const double y = interactive ? rawY : std::round(rawY);
    return {x, y, thumbSize.width, thumbSize.height};
}

std::shared_ptr<LiquidLensView> Slider::liquidLensView() const {
    const_cast<Slider *>(this)->ensureVisualElement();
    return visualElement_ ? visualElement_->lensView() : nullptr;
}

bool Slider::isTracking() const {
    return Control::isTracking() || isInteractivelyTracking();
}

bool Slider::isInteractivelyTracking() const {
    return visualElement_ && visualElement_->isInteractivelyChanging();
}

ipr::Size Slider::sizeThatFits(ipr::Size availableSize) const {
    double minWidth = defaultRestingThumbSize.width;
    double height = minimumControlHeight;

    if (const auto &minImage = data_->minimumValueImage()) {
        minWidth += minImage->size().width + valueImageSpacing;
        height = std::max(height, minImage->size().height);
    }
    if (const auto &maxImage = data_->maximumValueImage()) {
        minWidth += maxImage->size().width + valueImageSpacing;
        height = std::max(height, maxImage->size().height);
    }

    const double width =
        std::isfinite(availableSize.width) ? std::max(availableSize.width, minWidth) : minWidth;
    return {width, height};
}

void Slider::setBounds(ipr::Rect bounds) {
    Control::setBounds(bounds);
    ensureVisualElement();
    if (visualElement_) {
        visualElement_->setFrame(this->bounds());
        visualElement_->layoutIfNeeded();
    }
    setNeedsLayout();
}

void Slider::setFrame(ipr::Rect frame) {
    Control::setFrame(frame);
    ensureVisualElement();
    if (visualElement_) {
        visualElement_->setFrame(bounds());
        visualElement_->layoutIfNeeded();
    }
    setNeedsLayout();
}

void Slider::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    Control::setSemanticContentAttribute(attribute);
    ensureVisualElement();
    if (visualElement_) {
        visualElement_->setSemanticContentAttribute(attribute);
        visualElement_->setNeedsLayout();
    }
    setNeedsLayout();
}

std::shared_ptr<View> Slider::hitTest(ipr::Point point) {
    ensureVisualElement();
    return Control::hitTest(point);
}

bool Slider::gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) {
    ensureVisualElement();
    if (visualElement_) {
        return visualElement_->gestureRecognizerShouldBegin(gestureRecognizer);
    }
    return Control::gestureRecognizerShouldBegin(gestureRecognizer);
}

void Slider::layoutSubviews() {
    ensureVisualElement();
    if (visualElement_) {
        visualElement_->setFrame(bounds());
    }
}

void Slider::didMoveToWindow() {
    Control::didMoveToWindow();
    ensureVisualElement();
}

void Slider::stateDidChange() {
    Control::stateDidChange();
    data_->setEnabled(isEnabled());
    if (visualElement_ && visualElement_->isEnabled() != isEnabled()) {
        visualElement_->setEnabled(isEnabled());
    }
}

void Slider::traitCollectionDidChange(const TraitCollection &previous) {
    Control::traitCollectionDidChange(previous);
    if (visualElement_) {
        visualElement_->setNeedsLayout();
    }
    setNeedsLayout();
}

bool Slider::beginTracking(const std::shared_ptr<Touch> &, const Event &) {
    return false;
}

} // namespace uiui
