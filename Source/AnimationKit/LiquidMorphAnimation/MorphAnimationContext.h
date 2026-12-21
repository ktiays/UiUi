//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <memory>
#include <vector>

namespace uiui::detail::animationKit {
// Opaque host-side handle identifying a morph item's view and container. Passed back to
// MorphAnimationContext when arranging reparenting views.
class MorphItemCoordinator {
    public:
    virtual ~MorphItemCoordinator() = default;
};

// Host interface implemented by the view layer to provide the shared morph container and reparenting views.
class MorphAnimationContext {
    public:
    virtual ~MorphAnimationContext() = default;

    // Places the shared animation container; called at the start of every step.
    virtual void configureMorphAnimationHierarchyIfNeeded(const MorphItemCoordinator *initialItem) = 0;

    // Called once at the end of every step with the step's destination items, one per blob.
    virtual void configureReparentingView(const std::vector<const MorphItemCoordinator *> &items) = 0;

    virtual void teardown() = 0;
};
} // namespace uiui::detail::animationKit
