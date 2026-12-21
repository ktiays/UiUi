//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/Transition/TransitionContext.h"

namespace uiui {
// A transient observer of the context; retaining it never retains controllers.
class TransitionCoordinator {
    public:
    using Callback = std::function<void(const TransitionContext &)>;
    using Animation = std::function<void(const TransitionContext &, double)>;

    std::shared_ptr<TransitionContext> context() const {
        return context_.lock();
    }

    bool animateAlongsideTransition(Animation animation, Callback completion = {});

    bool notifyWhenInteractionChanges(Callback callback);

    private:
    friend class TransitionContext;
    friend class ViewController;

    void sample(double progress);

    void interactionChanged();

    void complete();

    std::weak_ptr<TransitionContext> context_;
    std::vector<Animation> animations_;
    std::vector<Callback> completions_;
    std::vector<Callback> interactionCallbacks_;
};
} // namespace uiui
