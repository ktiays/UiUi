//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Feedback/CanvasFeedbackGenerator/CanvasFeedbackGenerator.h"

namespace uiui {
std::shared_ptr<CanvasFeedbackGenerator> CanvasFeedbackGenerator::create(const std::shared_ptr<View> &view) {
    auto generator = std::make_shared<CanvasFeedbackGenerator>();
    addToView(generator, view);
    return generator;
}

void CanvasFeedbackGenerator::alignmentOccurred(ipr::Point location) {
    play(Feedback::Alignment{}, location);
}

void CanvasFeedbackGenerator::pathCompleted(ipr::Point location) {
    play(Feedback::PathCompletion{}, location);
}
} // namespace uiui
