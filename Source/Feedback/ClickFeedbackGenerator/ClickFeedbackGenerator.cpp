//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Feedback/ClickFeedbackGenerator/ClickFeedbackGenerator.h"

namespace uiui {
std::shared_ptr<ClickFeedbackGenerator> ClickFeedbackGenerator::create(const std::shared_ptr<View> &view) {
    auto generator = std::make_shared<ClickFeedbackGenerator>();
    addToView(generator, view);
    return generator;
}

void ClickFeedbackGenerator::pressedDown() {
    play(Feedback::PressedDown{}, std::nullopt);
}

void ClickFeedbackGenerator::pressedDown(ipr::Point location) {
    play(Feedback::PressedDown{}, location);
}

void ClickFeedbackGenerator::pressedUp() {
    play(Feedback::PressedUp{}, std::nullopt);
}

void ClickFeedbackGenerator::pressedUp(ipr::Point location) {
    play(Feedback::PressedUp{}, location);
}

void ClickFeedbackGenerator::userInteractionStarted() {
    activate();
}

void ClickFeedbackGenerator::userInteractionStarted(ipr::Point) {
    activate();
}

void ClickFeedbackGenerator::userInteractionEnded() {
    if (isActive()) {
        deactivate();
    }
}

void ClickFeedbackGenerator::userInteractionEnded(ipr::Point) {
    userInteractionEnded();
}

void ClickFeedbackGenerator::userInteractionCancelled() {
    if (isActive()) {
        deactivate();
    }
}

void ClickFeedbackGenerator::userInteractionCancelled(ipr::Point) {
    userInteractionCancelled();
}
} // namespace uiui
