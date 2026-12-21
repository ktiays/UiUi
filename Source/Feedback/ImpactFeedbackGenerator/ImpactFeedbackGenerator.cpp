//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Feedback/ImpactFeedbackGenerator/ImpactFeedbackGenerator.h"
#include <algorithm>
#include <cmath>

namespace uiui {
std::shared_ptr<ImpactFeedbackGenerator>
ImpactFeedbackGenerator::create(ImpactFeedbackStyle style, const std::shared_ptr<View> &view) {
    auto generator = std::make_shared<ImpactFeedbackGenerator>(style);
    addToView(generator, view);
    return generator;
}

ImpactFeedbackGenerator::ImpactFeedbackGenerator(ImpactFeedbackStyle style) : style_(style) {}

void ImpactFeedbackGenerator::impactOccurred() {
    impactOccurred(1.0, std::optional<ipr::Point>());
}

void ImpactFeedbackGenerator::impactOccurred(ipr::Point location) {
    impactOccurred(1.0, std::optional<ipr::Point>(location));
}

void ImpactFeedbackGenerator::impactOccurred(double intensity) {
    impactOccurred(intensity, std::optional<ipr::Point>());
}

void ImpactFeedbackGenerator::impactOccurred(double intensity, ipr::Point location) {
    impactOccurred(intensity, std::optional<ipr::Point>(location));
}

void ImpactFeedbackGenerator::impactOccurred(double intensity, std::optional<ipr::Point> location) {
    // UIKit clamps to [0, 1] and scales the configuration's haptic volume by the result; a NaN
    // intensity clamps to zero there (fmax(NaN, 0) is 0).
    const double clamped = std::isnan(intensity) ? 0.0 : std::clamp(intensity, 0.0, 1.0);
    play(Feedback::Impact{clamped}, location);
}
} // namespace uiui
