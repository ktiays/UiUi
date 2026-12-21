//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/Control/Control.h"
#include "UiUi/Views/LiquidLens/LiquidLensView.h"

namespace uiui {
namespace detail {
class SwitchModernVisualElement;
}

// UISwitch. Its visual element draws the switch and recognizes its gestures; the switch sends
// ValueChanged when the element reports a committed change and TouchUpInside when a tap toggles it.
class Switch : public Control {
    public:
    Switch();

    ~Switch() override;

    bool isOn() const;

    const std::optional<Color> &onTintColor() const;

    void setOnTintColor(std::optional<Color> color);

    void setOn(bool on, bool animated = false);

    std::shared_ptr<LiquidLensView> liquidLensView() const;

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    ControlEvent controlEventsForActionTriggered() const override {
        return ControlEvent::ValueChanged;
    }

    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    protected:
    void layoutSubviews() override;

    void stateDidChange() override;

    private:
    friend class detail::SwitchModernVisualElement;

    void ensureVisualElement();

    void setOn(bool on, bool animated, bool notifyingVisualElement);

    void visualElement(detail::SwitchModernVisualElement &visualElement, bool transitionedToOn);

    void visualElementHadTouchUpInside(detail::SwitchModernVisualElement &visualElement);

    std::shared_ptr<detail::SwitchModernVisualElement> visualElement_;
    bool on_ = false;
    std::optional<Color> onTintColor_;
};
} // namespace uiui
