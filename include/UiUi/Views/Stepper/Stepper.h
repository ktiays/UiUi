//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Images/Image.h"
#include "UiUi/Views/Control/Control.h"
#include <map>
#include <utility>

namespace uiui {

namespace detail {
class StepperHorizontalVisualElement;
} // namespace detail

// UIStepper: a two-segment control that increments or decrements a numeric value, delegating layout,
// appearance, touch tracking, and autorepeat timing to its horizontal visual element
// (UIStepperHorizontalVisualElement).
class Stepper : public Control {
    public:
    Stepper();

    ~Stepper() override;

    double value() const {
        return value_;
    }

    // Clamps to [minimumValue, maximumValue] without sending ValueChanged.
    void setValue(double value);

    double minimumValue() const {
        return minimumValue_;
    }

    // Raises maximumValue when minimumValue exceeds it, then clamps value.
    void setMinimumValue(double minimumValue);

    double maximumValue() const {
        return maximumValue_;
    }

    // Lowers minimumValue when maximumValue falls below it, then clamps value.
    void setMaximumValue(double maximumValue);

    double stepValue() const {
        return stepValue_;
    }

    // Throws std::invalid_argument unless stepValue > 0.
    void setStepValue(double stepValue);

    bool isContinuous() const {
        return continuous_;
    }

    void setContinuous(bool continuous);

    bool autorepeat() const {
        return autorepeat_;
    }

    void setAutorepeat(bool autorepeat);

    bool wraps() const {
        return wraps_;
    }

    void setWraps(bool wraps);

    void setBackgroundImage(std::shared_ptr<const Image> image, ControlState state = ControlState::Normal);

    std::shared_ptr<const Image> backgroundImage(ControlState state = ControlState::Normal) const;

    void setDividerImage(std::shared_ptr<const Image> image, ControlState leftState, ControlState rightState);

    std::shared_ptr<const Image> dividerImage(ControlState leftState, ControlState rightState) const;

    void setIncrementImage(std::shared_ptr<const Image> image, ControlState state = ControlState::Normal);

    std::shared_ptr<const Image> incrementImage(ControlState state = ControlState::Normal) const;

    void setDecrementImage(std::shared_ptr<const Image> image, ControlState state = ControlState::Normal);

    std::shared_ptr<const Image> decrementImage(ControlState state = ControlState::Normal) const;

    // Preserves frame.origin and enforces sizeThatFits.
    void setFrame(ipr::Rect frame) override;

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    bool pointMostlyInside(ipr::Point point, const Event *event) const override;

    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    void didMoveFromWindow(
        const std::shared_ptr<View> &fromWindow, const std::shared_ptr<View> &toWindow
    ) override;

    ControlEvent controlEventsForActionTriggered() const override {
        return ControlEvent::ValueChanged;
    }

    protected:
    void layoutSubviews() override;

    void stateDidChange() override;

    bool beginTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    bool continueTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    void endTracking(const std::shared_ptr<Touch> &touch, const Event &event) override;

    void cancelTracking(const Event *event) override;

    private:
    friend class detail::StepperHorizontalVisualElement;

    void ensureVisualElement();

    void visualElementDidSetValue(detail::StepperHorizontalVisualElement &visualElement);

    void visualElementSendValueChangedEvent(detail::StepperHorizontalVisualElement &visualElement);

    void emitValueChanged();

    using DividerKey = std::pair<uint64_t, uint64_t>;

    std::shared_ptr<detail::StepperHorizontalVisualElement> visualElement_;
    double value_ = 0.0;
    double minimumValue_ = 0.0;
    double maximumValue_ = 100.0;
    double stepValue_ = 1.0;
    bool continuous_ = true;
    bool autorepeat_ = true;
    bool wraps_ = false;
    std::map<uint64_t, std::shared_ptr<const Image>> backgroundImages_;
    std::map<DividerKey, std::shared_ptr<const Image>> dividerImages_;
    std::map<uint64_t, std::shared_ptr<const Image>> incrementImages_;
    std::map<uint64_t, std::shared_ptr<const Image>> decrementImages_;
};

} // namespace uiui
