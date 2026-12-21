//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Images/Image.h"
#include "UiUi/Views/Control/Control.h"
#include "UiUi/Views/LiquidLens/LiquidLensView.h"
#include <cstdint>
#include <memory>
#include <optional>

namespace uiui {
namespace detail {
class SliderDataModel;
class SliderGlassVisualElement;
} // namespace detail

enum class SliderStyle : uint8_t {
    Default = 0,
    Thumbless = 1,
};

// UISlider backed by its glass visual element.
class Slider : public Control {
    public:
    Slider();

    ~Slider() override;

    float value() const;

    void setValue(float value);

    void setValue(float value, bool animated);

    float minimumValue() const;

    void setMinimumValue(float minimumValue);

    float maximumValue() const;

    void setMaximumValue(float maximumValue);

    bool isContinuous() const;

    void setContinuous(bool continuous);

    SliderStyle sliderStyle() const;

    void setSliderStyle(SliderStyle style);

    const std::optional<Color> &minimumTrackTintColor() const;

    void setMinimumTrackTintColor(std::optional<Color> color);

    const std::optional<Color> &maximumTrackTintColor() const;

    void setMaximumTrackTintColor(std::optional<Color> color);

    const std::optional<Color> &thumbTintColor() const;

    void setThumbTintColor(std::optional<Color> color);

    std::shared_ptr<const Image> minimumValueImage() const;

    void setMinimumValueImage(std::shared_ptr<const Image> image);

    std::shared_ptr<const Image> maximumValueImage() const;

    void setMaximumValueImage(std::shared_ptr<const Image> image);

    std::shared_ptr<const Image> thumbImage(ControlState state) const;

    void setThumbImage(std::shared_ptr<const Image> image, ControlState state = ControlState::Normal);

    std::shared_ptr<const Image> currentThumbImage() const;

    ipr::Rect minimumValueImageRectForBounds(ipr::Rect bounds) const;

    ipr::Rect maximumValueImageRectForBounds(ipr::Rect bounds) const;

    ipr::Rect trackRectForBounds(ipr::Rect bounds) const;

    ipr::Rect thumbRectForBounds(ipr::Rect bounds, ipr::Rect trackRect, float value) const;

    std::shared_ptr<LiquidLensView> liquidLensView() const;

    bool isTracking() const;

    bool isInteractivelyTracking() const;

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    void setBounds(ipr::Rect bounds) override;

    void setFrame(ipr::Rect frame) override;

    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    bool gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) override;

    ControlEvent controlEventsForActionTriggered() const override {
        return ControlEvent::ValueChanged;
    }

    protected:
    void layoutSubviews() override;

    void didMoveToWindow() override;

    void stateDidChange() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    bool beginTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    private:
    friend class detail::SliderGlassVisualElement;

    void ensureVisualElement();

    bool layoutsRightToLeft() const;

    std::shared_ptr<detail::SliderDataModel> data_;
    std::shared_ptr<detail::SliderGlassVisualElement> visualElement_;
    SliderStyle sliderStyle_ = SliderStyle::Default;
};

} // namespace uiui
