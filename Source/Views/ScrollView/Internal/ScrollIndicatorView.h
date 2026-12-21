//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"

namespace uiui::detail {

// One axis's indicator. The view itself is transparent; a fill subview with a continuous corner curve
// draws it (roundedFillView). While scrubbing the fill widens from 3 to 8 points outward from the scroll
// view's edge, with a corner radius of 4, without changing the indicator's frame.
class ScrollIndicatorView final : public View {
    public:
    static constexpr double Thickness = 3;
    static constexpr double ExpandedThickness = 8;

    explicit ScrollIndicatorView(bool vertical);

    bool isVertical() const {
        return vertical_;
    }

    void setFillColor(Color color);

    bool isExpanded() const {
        return expanded_;
    }

    // Springs over 0.2 seconds to expand and 0.3 seconds to collapse, without bounce.
    void setExpanded(bool expanded, bool animated);

    protected:
    void layoutSubviews() override;

    private:
    void ensureFill();

    ipr::Rect fillFrame() const;

    bool vertical_;
    bool expanded_ = false;
    Color color_;
    std::shared_ptr<View> fill_;
};

} // namespace uiui::detail
