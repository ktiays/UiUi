//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Images/Image.h"
#include <vector>

namespace uiui::detail::button {
// Retains finished pixels, including the current blend when a transition is interrupted.
// Text shaping never runs during animation or from the renderer's image callback.
class ContentTransition {
    public:
    void begin(const std::shared_ptr<const Image> &from, std::shared_ptr<const Image> to);

    std::shared_ptr<const Image> image(double progress) const;

    void clear();

    private:
    std::shared_ptr<const Image> target_;
    ipr::Size pixelSize_;
    double scale_ = 1;
    std::vector<uint8_t> from_;
    std::vector<uint8_t> to_;
};

double feedbackProgress(double fraction);
} // namespace uiui::detail::button
