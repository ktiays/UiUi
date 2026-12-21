//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Interactions/PointerInteraction/PointerEffect.h"

namespace uiui::detail::segmentedControl {

// UISegmentedControlPointerLiftEffect: the lift effect of the selected segment, which the size rules do
// not resolve.
class SegmentedControlPointerLiftEffect final : public PointerLiftEffect {
    public:
    using PointerLiftEffect::PointerLiftEffect;

    uint64_t options() const override {
        return PointerLiftEffect::options() & ~pointerStyleOption::ResolvesBySize;
    }

    std::shared_ptr<PointerEffect> copy() const override {
        return std::make_shared<SegmentedControlPointerLiftEffect>(preview_);
    }
};

// UISegmentedControlPointerHighlightEffect: the highlight effect of the other segments.
class SegmentedControlPointerHighlightEffect final : public PointerHighlightEffect {
    public:
    using PointerHighlightEffect::PointerHighlightEffect;

    uint64_t options() const override {
        return PointerHighlightEffect::options() & ~pointerStyleOption::ResolvesBySize;
    }

    std::shared_ptr<PointerEffect> copy() const override {
        return std::make_shared<SegmentedControlPointerHighlightEffect>(preview_);
    }
};

} // namespace uiui::detail::segmentedControl
