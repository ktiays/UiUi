//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Feedback/FeedbackGenerator/FeedbackGenerator.h"

namespace uiui {
// UISelectionFeedbackGenerator: feedback for a change of selection, such as a picker wheel's tick.
class SelectionFeedbackGenerator : public FeedbackGenerator {
    public:
    // A generator that plays for `view` and is added to it as an interaction.
    static std::shared_ptr<SelectionFeedbackGenerator> create(const std::shared_ptr<View> &view);

    // A generator with no view.
    SelectionFeedbackGenerator() = default;

    FeedbackGeneratorConfiguration configuration() const override {
        return {FeedbackGeneratorConfiguration::Selection{}};
    }

    void selectionChanged();

    void selectionChanged(ipr::Point location);
};
} // namespace uiui
