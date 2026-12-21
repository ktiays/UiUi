//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include <optional>

namespace uiui {
// A view filled with the dimming color whose opacity is the dimming amount.
class ParallaxDimmingView final : public View {
    public:
    // The override color, or black at alpha 0.1; the dimming amount starts at 1.
    static std::shared_ptr<ParallaxDimmingView>
    make(ipr::Rect frame, std::optional<Color> overrideDimmingColor);

    explicit ParallaxDimmingView(Color dimmingColor) : dimmingColor_(std::move(dimmingColor)) {}

    double backgroundDimmingAmount() const {
        return backgroundDimmingAmount_;
    }

    // The amount is the view's alpha.
    void setBackgroundDimmingAmount(double amount);

    const Color &dimmingColor() const {
        return dimmingColor_;
    }

    private:
    Color dimmingColor_;
    double backgroundDimmingAmount_ = 1;
};
} // namespace uiui
