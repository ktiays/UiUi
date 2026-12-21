//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Feedback/FeedbackGenerator/FeedbackGenerator.h"

namespace uiui {
// UICanvasFeedbackGenerator: feedback for drawing and canvas editing. Every occurrence carries a location,
// so the platform can play it on the input device, as UIKit plays it on Apple Pencil Pro.
class CanvasFeedbackGenerator : public FeedbackGenerator {
    public:
    // A generator that plays for `view` and is added to it as an interaction.
    static std::shared_ptr<CanvasFeedbackGenerator> create(const std::shared_ptr<View> &view);

    // A generator with no view.
    CanvasFeedbackGenerator() = default;

    FeedbackGeneratorConfiguration configuration() const override {
        return {FeedbackGeneratorConfiguration::Canvas{}};
    }

    // An object snapped to a guide or to another object. `location` is in the coordinates of the
    // generator's view.
    void alignmentOccurred(ipr::Point location);

    // A drawn path closed into a shape. `location` is in the coordinates of the generator's view.
    void pathCompleted(ipr::Point location);
};
} // namespace uiui
