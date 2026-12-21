//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Traits/TraitCollection.h"

namespace uiui {
class View;
}

namespace uiui::detail {

// UIKit's fallback trait environment: the environment whose traits a view created outside the view
// hierarchy starts with. A view makes itself the current environment while it reacts to a trait change or
// rebuilds its content, so the views it creates start with its traits; otherwise the environment is the
// base one the hosts describe (Application::baseFallbackTraitCollection). State of the owning thread.

const View *setCurrentFallbackEnvironment(const View *environment);

void restorePreviousFallbackEnvironment(const View *previous);

// The current environment's traits.
TraitCollection currentFallbackTraitCollection();

class FallbackEnvironmentScope {
    public:
    explicit FallbackEnvironmentScope(const View *environment)
        : previous_(setCurrentFallbackEnvironment(environment)) {}

    ~FallbackEnvironmentScope() {
        restorePreviousFallbackEnvironment(previous_);
    }

    FallbackEnvironmentScope(const FallbackEnvironmentScope &) = delete;

    FallbackEnvironmentScope &operator=(const FallbackEnvironmentScope &) = delete;

    private:
    const View *previous_;
};

} // namespace uiui::detail
