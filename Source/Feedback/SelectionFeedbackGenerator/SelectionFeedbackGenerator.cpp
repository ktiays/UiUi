//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Feedback/SelectionFeedbackGenerator/SelectionFeedbackGenerator.h"

namespace uiui {
std::shared_ptr<SelectionFeedbackGenerator> SelectionFeedbackGenerator::create(const std::shared_ptr<View> &view) {
    auto generator = std::make_shared<SelectionFeedbackGenerator>();
    addToView(generator, view);
    return generator;
}

void SelectionFeedbackGenerator::selectionChanged() {
    play(Feedback::SelectionChange{}, std::nullopt);
}

void SelectionFeedbackGenerator::selectionChanged(ipr::Point location) {
    play(Feedback::SelectionChange{}, location);
}
} // namespace uiui
