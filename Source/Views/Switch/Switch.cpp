//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/Switch/Switch.h"
#include "Source/Views/Switch/Internal/SwitchModernVisualElement.h"

namespace uiui {
Switch::Switch() {
    layer()->setName("Switch");
}

Switch::~Switch() = default;

bool Switch::isOn() const {
    return on_;
}

const std::optional<Color> &Switch::onTintColor() const {
    return onTintColor_;
}

void Switch::setOnTintColor(std::optional<Color> color) {
    onTintColor_ = std::move(color);
    if (visualElement_) {
        visualElement_->setOnTintColor(onTintColor_);
    }
}

std::shared_ptr<LiquidLensView> Switch::liquidLensView() const {
    const_cast<Switch *>(this)->ensureVisualElement();
    return visualElement_->knobView();
}

void Switch::ensureVisualElement() {
    if (visualElement_) {
        return;
    }
    visualElement_ = detail::SwitchModernVisualElement::create();
    visualElement_->setSwitchControl(std::static_pointer_cast<Switch>(shared_from_this()));
    addSubview(visualElement_);
    visualElement_->setOnTintColor(onTintColor_);
    visualElement_->setOn(on_, false);
    visualElement_->setEnabled(isEnabled());
    visualElement_->setSemanticContentAttribute(semanticContentAttribute());
}

ipr::Size Switch::sizeThatFits(ipr::Size) const {
    return {63, 28};
}

void Switch::setOn(bool on, bool animated) {
    setOn(on, animated, true);
}

void Switch::setOn(bool on, bool animated, bool notifyingVisualElement) {
    if (on_ == on) {
        return;
    }
    on_ = on;
    if (notifyingVisualElement && visualElement_) {
        visualElement_->setOn(on, animated);
    }
}

void Switch::visualElement(detail::SwitchModernVisualElement &, bool transitionedToOn) {
    setOn(transitionedToOn, false, false);
    // _sendActionsForEvents:withEvent: follows ValueChanged, the switch's controlEventsForActionTriggered,
    // with PrimaryActionTriggered.
    sendActionsForEvents(ControlEvent::ValueChanged, nullptr);
}

void Switch::visualElementHadTouchUpInside(detail::SwitchModernVisualElement &) {
    sendActionsForEvents(ControlEvent::TouchUpInside, nullptr);
}

void Switch::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    Control::setSemanticContentAttribute(attribute);
    if (visualElement_) {
        visualElement_->setSemanticContentAttribute(attribute);
    } else {
        ensureVisualElement();
    }
}

void Switch::layoutSubviews() {
    ensureVisualElement();
    const auto rect = bounds();
    visualElement_->setFrame(
        {rect.origin.x + (rect.size.width - 63) / 2, rect.origin.y + (rect.size.height - 28) / 2, 63, 28}
    );
}

void Switch::stateDidChange() {
    Control::stateDidChange();
    // The element's own alpha 1 or 0.5 and its user interaction. The track and the knob keep alpha 1, so
    // the knob covers the track before the group is dimmed.
    if (visualElement_ && visualElement_->isEnabled() != isEnabled()) {
        visualElement_->setEnabled(isEnabled());
    }
}
} // namespace uiui
