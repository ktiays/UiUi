//
//  Created by ktiays on 2026/9/24.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Interactions/PassthroughScrollInteraction/PassthroughScrollGestureRecognizer.h"
#include "UiUi/Interactions/Interaction.h"
#include <functional>

namespace uiui::detail {
class PassthroughGateGestureRecognizer;

// Lets contacts on a view's background reach the content behind it while the view reacts to them. Its view
// passes those contacts through in hit testing; the interaction watches them from the window with a
// passthrough recognizer and a gate. A drag (and a secondary button) is handed to the content once the
// delegate accepts it; a tap is eaten when the interaction eats touches; a hold is eaten and not reported.
class PassthroughScrollInteraction final : public Interaction {
    public:
    PassthroughScrollInteraction();

    ~PassthroughScrollInteraction() override;

    // `passthroughScrollInteraction:shouldInteractAtLocation:withEvent:`, in window coordinates.
    void setShouldInteract(std::function<bool(ipr::Point)> callback) {
        shouldInteract_ = std::move(callback);
    }

    // `passthroughScrollInteractionDidRecognize:atLocation:`; true lets the content have the
    // contact.
    void setDidRecognize(std::function<bool(PassthroughEndReason, ipr::Point)> callback) {
        didRecognize_ = std::move(callback);
    }

    bool eatsTouches() const {
        return eatsTouches_;
    }

    void setEatsTouches(bool eats);

    void didMoveToView(const std::shared_ptr<View> &view) override;

    protected:
    void didMoveToWindow(
        const std::shared_ptr<Window> &oldWindow, const std::shared_ptr<Window> &newWindow
    ) override;

    private:
    void attachToWindow(const std::shared_ptr<Window> &window);

    void handlePassthroughRecognizer(PassthroughScrollGestureRecognizer &recognizer);

    void handleEnd(PassthroughEndReason reason, ipr::Point location);

    std::shared_ptr<PassthroughScrollGestureRecognizer> passthrough_;
    std::shared_ptr<PassthroughGateGestureRecognizer> gate_;
    std::function<bool(ipr::Point)> shouldInteract_;
    std::function<bool(PassthroughEndReason, ipr::Point)> didRecognize_;
    std::weak_ptr<Window> window_;
    bool eatsTouches_ = true;
};
} // namespace uiui::detail
