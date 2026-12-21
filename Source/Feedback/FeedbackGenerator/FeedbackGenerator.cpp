//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Feedback/FeedbackGenerator/FeedbackGenerator.h"
#include "UiUi/Application/Application.h"
#include "UiUi/Application/Window.h"

namespace uiui {
FeedbackGenerator::~FeedbackGenerator() = default;

void FeedbackGenerator::prepare() {
    if (auto *target = performer()) {
        target->prepare();
    }
}

void FeedbackGenerator::activate() {
    // Resolved first: a performer made now takes over the earlier activations, then this one.
    auto *target = performer();
    ++activationCount_;
    if (target) {
        target->activate();
    }
}

void FeedbackGenerator::deactivate() {
    if (activationCount_ == 0) {
        return;
    }
    auto *target = performer();
    --activationCount_;
    if (target) {
        target->deactivate();
    }
}

void FeedbackGenerator::play(decltype(Feedback::occurrence) occurrence, std::optional<ipr::Point> location) {
    auto *target = performer();
    if (!target) {
        return;
    }
    Feedback feedback{std::move(occurrence), std::nullopt};
    // The location reaches the platform in the coordinates of the host surface, where UIKit's generators
    // take it in their view's.
    if (location && performerFromScene_) {
        const auto host = view();
        const auto window = host ? host->window() : nullptr;
        if (window) {
            if (const auto point = host->convertPointToView(*location, window)) {
                feedback.location = window->convertPointToSuperview(*point);
            }
        }
    }
    target->perform(feedback);
}

void FeedbackGenerator::addToView(
    const std::shared_ptr<FeedbackGenerator> &generator, const std::shared_ptr<View> &view
) {
    if (view) {
        view->addInteraction(generator);
    }
}

FeedbackPerformer *FeedbackGenerator::performer() {
    const auto host = view();
    const auto window = host ? host->window() : nullptr;
    auto scene = window ? window->windowScene() : nullptr;
    if (scene && !scene->feedbackPerformerProvider()) {
        scene.reset();
    }
    const bool fromScene = scene != nullptr;
    const bool sourceChanged =
        fromScene != performerFromScene_ || (fromScene && performerScene_.lock() != scene);
    // A source without a performer is asked again, so a provider the host sets later takes effect.
    if (sourceChanged || !performer_) {
        performer_.reset();
        const auto &provider =
            fromScene ? scene->feedbackPerformerProvider() : Application::feedbackPerformerProvider();
        if (provider) {
            performer_ = provider(configuration());
        }
        // A new performer starts inactive; it takes over the activations that have not ended.
        if (performer_) {
            for (int activation = 0; activation < activationCount_; ++activation) {
                performer_->activate();
            }
        }
        performerScene_ = scene;
        performerFromScene_ = fromScene;
    }
    return performer_.get();
}
} // namespace uiui
