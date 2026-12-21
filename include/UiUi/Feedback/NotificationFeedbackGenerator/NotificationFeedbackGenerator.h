//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Feedback/FeedbackGenerator/FeedbackGenerator.h"

namespace uiui {
// UINotificationFeedbackGenerator: feedback for the outcome of a task or action.
class NotificationFeedbackGenerator : public FeedbackGenerator {
    public:
    // A generator that plays for `view` and is added to it as an interaction.
    static std::shared_ptr<NotificationFeedbackGenerator> create(const std::shared_ptr<View> &view);

    // A generator with no view.
    NotificationFeedbackGenerator() = default;

    FeedbackGeneratorConfiguration configuration() const override {
        return {FeedbackGeneratorConfiguration::Notification{}};
    }

    void notificationOccurred(NotificationFeedbackType type);

    void notificationOccurred(NotificationFeedbackType type, ipr::Point location);
};
} // namespace uiui
