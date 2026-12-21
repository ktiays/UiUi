//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Application/WindowScene.h"
#include "UiUi/Feedback/FeedbackGenerator/FeedbackPerformer.h"

namespace uiui {
// Platform run loops feed scene coordinates; the library does not own an OS run loop.
class Application : public Responder {
    public:
    void addScene(std::shared_ptr<WindowScene> scene);

    void removeScene(const std::shared_ptr<WindowScene> &scene);

    std::vector<std::shared_ptr<WindowScene>> connectedScenes() const {
        return scenes_;
    }

    // Host touch input for one of the application's scenes: one digitizer frame in scene coordinates.
    virtual void sendEvent(const TouchesFrame &frame, const std::shared_ptr<WindowScene> &scene);

    // UIApplication.userInterfaceLayoutDirection: the direction of the process's interface. As UIKit's, it
    // is computed on first use from the process's default writing direction, so views created before any
    // host exists take it; hosts set it from the platform application. A layout direction trait left
    // unspecified resolves to it, and a new view's reversed layout direction starts from it  Process-wide
    // state of the owning thread.
    static UserInterfaceLayoutDirection userInterfaceLayoutDirection();

    static void setUserInterfaceLayoutDirection(UserInterfaceLayoutDirection direction);

    // The traits of the base fallback environment, which a view created outside a window starts with: in
    // UIKit the most active window scene's traits, else the main screen's. Hosts set them to the traits of
    // the scene they present; until then every trait is unspecified. Process-wide state of the owning
    // thread.
    static const TraitCollection &baseFallbackTraitCollection();

    static void setBaseFallbackTraitCollection(TraitCollection traits);

    // Makes the performers of the feedback generators that have no view in a window scene: those made
    // without a view, which UIKit plays process-wide, and those whose view is in no window. Hosts set it
    // from the platform; until then such generators play nothing. Process-wide state of the owning thread.
    static const FeedbackPerformerProvider &feedbackPerformerProvider();

    static void setFeedbackPerformerProvider(FeedbackPerformerProvider provider);

    private:
    std::vector<std::shared_ptr<WindowScene>> scenes_;
};
} // namespace uiui
