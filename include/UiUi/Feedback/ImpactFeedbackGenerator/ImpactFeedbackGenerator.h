//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Feedback/FeedbackGenerator/FeedbackGenerator.h"

namespace uiui {
// UIImpactFeedbackGenerator: feedback for a physical impact, such as a view snapping into place.
class ImpactFeedbackGenerator : public FeedbackGenerator {
    public:
    // A generator that plays for `view` and is added to it as an interaction.
    static std::shared_ptr<ImpactFeedbackGenerator>
    create(ImpactFeedbackStyle style, const std::shared_ptr<View> &view);

    // A generator with no view. UIKit's -init plays the impact configuration's default, the medium style.
    explicit ImpactFeedbackGenerator(ImpactFeedbackStyle style = ImpactFeedbackStyle::Medium);

    ImpactFeedbackStyle style() const {
        return style_;
    }

    FeedbackGeneratorConfiguration configuration() const override {
        return {FeedbackGeneratorConfiguration::Impact{style_}};
    }

    // An impact at full intensity.
    void impactOccurred();

    void impactOccurred(ipr::Point location);

    // The intensity is clamped to [0, 1].
    void impactOccurred(double intensity);

    void impactOccurred(double intensity, ipr::Point location);

    private:
    void impactOccurred(double intensity, std::optional<ipr::Point> location);

    ImpactFeedbackStyle style_;
};
} // namespace uiui
