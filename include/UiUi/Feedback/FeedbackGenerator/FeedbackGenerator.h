//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Feedback/FeedbackGenerator/FeedbackPerformer.h"
#include "UiUi/Interactions/Interaction.h"

namespace uiui {
class WindowScene;

// UIFeedbackGenerator: the abstract base of the haptic feedback generators. As UIKit's since iOS 17.5, a
// generator is an interaction of the view it plays for; the create functions of the concrete generators
// add it to that view. A generator constructed without a view plays as UIKit's -init does.  UiUi keeps the
// generator API; a FeedbackPerformer from the platform plays the feedback. The generator takes its
// performer from the provider of its view's window scene, which the host sets
// (WindowScene::setFeedbackPerformerProvider); without a view in a scene, from the application's
// (Application::setFeedbackPerformerProvider). The provider makes the performer from the generator's
// configuration. The generator makes a new performer when that source changes. Generators and their
// performers are used on the owning UI thread.
class FeedbackGenerator : public Interaction {
    public:
    ~FeedbackGenerator() override;

    // The platform keeps the hardware ready for a few seconds, or until the generator plays, so the
    // feedback plays without latency.
    void prepare();

    void activate();

    // Ends one activation. Does nothing when the generator is not active.
    void deactivate();

    // Whether an activation has not ended. UiUi counts the activations made through activate; preparation
    // and the platform's own activations are not visible to it.
    bool isActive() const {
        return activationCount_ > 0;
    }

    // What the generator was made with. Providers make the generator's performer from it.
    virtual FeedbackGeneratorConfiguration configuration() const = 0;

    protected:
    FeedbackGenerator() = default;

    // Plays `occurrence` through the performer. `location` is in the coordinates of the generator's view.
    void play(decltype(Feedback::occurrence) occurrence, std::optional<ipr::Point> location);

    // Adds the new generator to `view` as an interaction, which -initWithConfiguration:view: does. A null
    // view adds it to none.
    static void
    addToView(const std::shared_ptr<FeedbackGenerator> &generator, const std::shared_ptr<View> &view);

    private:
    FeedbackPerformer *performer();

    std::unique_ptr<FeedbackPerformer> performer_;
    // The scene whose provider made the performer; empty when the application's made it.
    std::weak_ptr<WindowScene> performerScene_;
    bool performerFromScene_ = false;
    int activationCount_ = 0;
};
} // namespace uiui
