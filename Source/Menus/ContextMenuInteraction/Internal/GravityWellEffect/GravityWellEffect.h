//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Menus/ContextMenuInteraction/Internal/MorphingPlatterView/MorphingPlatterView.h"
#include <functional>
#include <memory>
#include <vector>

namespace uiui {
class View;
class Window;
} // namespace uiui

namespace uiui::detail::contextMenu {

struct SecondaryPlatterHandoff {
    std::shared_ptr<MorphingPlatterView> platter;
    PlatterHandoffState state;
};

struct GravityWellHandoff {
    std::shared_ptr<MorphingPlatterView> primaryPlatter;
    PlatterHandoffState primaryState;
    std::vector<SecondaryPlatterHandoff> secondaryPlatters;

    void tearDownAll() {
        if (primaryPlatter) {
            primaryPlatter->tearDown();
            primaryPlatter.reset();
        }
        for (auto &secondary : secondaryPlatters) {
            if (secondary.platter) {
                secondary.platter->tearDown();
            }
        }
        secondaryPlatters.clear();
    }
};

// _UIGravityWellEffect: drives the primary preview lift and gravitational attraction of secondary
// selected items toward the primary item during a long press, then either springs all bodies back to
// rest on cancellation or hands the live MorphingPlatterViews directly into the menu presentation.
class GravityWellEffect final {
    public:
    static std::shared_ptr<GravityWellEffect> create(
        const std::shared_ptr<View> &primarySource,
        const std::vector<std::shared_ptr<View>> &secondarySources,
        const std::shared_ptr<Window> &window
    );

    ~GravityWellEffect();

    void updateWithProgress(double progress);

    void end(bool animated, std::function<void()> onFinish = {});

    GravityWellHandoff endForHandOff();

    const std::shared_ptr<MorphingPlatterView> &primaryPlatter() const {
        return primaryPlatter_;
    }

    size_t secondaryCount() const {
        return secondaryBodies_.size();
    }

    private:
    struct SecondaryBody {
        std::shared_ptr<MorphingPlatterView> platter;
        double distanceFromPrimary = 0;
        double angleFromPrimary = 0;
    };

    GravityWellEffect() = default;

    std::shared_ptr<MorphingPlatterView> primaryPlatter_;
    std::vector<SecondaryBody> secondaryBodies_;
    bool ended_ = false;
};

} // namespace uiui::detail::contextMenu
