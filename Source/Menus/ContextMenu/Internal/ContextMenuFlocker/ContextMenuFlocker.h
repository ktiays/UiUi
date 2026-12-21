//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include "Source/Menus/ContextMenuInteraction/Internal/GravityWellEffect/GravityWellEffect.h"
#include <memory>
#include <vector>

namespace uiui {
class Label;
class View;
} // namespace uiui

namespace uiui::detail::contextMenu {

// _UIFlocker: flocks multi-selected secondary MorphingPlatterViews into a subtly offset, rotated stack
// behind the primary preview platter with 0.5-alpha ghost portals at their original positions and a
// count badge on the primary platter's top-right corner, follows the primary platter while panning, and
// unflocks back to the original cells on dismissal.
class ContextMenuFlocker final {
    public:
    static std::shared_ptr<ContextMenuFlocker> create(
        std::vector<SecondaryPlatterHandoff> secondaryPlatters,
        const std::shared_ptr<View> &platterTransitionView,
        const std::shared_ptr<MorphingPlatterView> &primaryPlatter
    );

    ~ContextMenuFlocker();

    void flock(bool animated);

    void unflock(bool animated);

    // Advances the flock spring (dampingRatio 1.0, response 0.3); returns true while still animating.
    bool advance(double delta);

    // Keeps stacked secondary platters and badge aligned with the primary platter (including during pan).
    void updateFlockLocation(ipr::Point primaryCenter, ipr::Size primaryRenderedSize, double primaryScale);

    size_t totalItemCount() const {
        return 1 + items_.size();
    }

    double flockProgress() const {
        return progress_;
    }

    void tearDown();

    private:
    struct FlockedItem {
        std::shared_ptr<MorphingPlatterView> platter;
        std::shared_ptr<View> ghostPortal;
        ipr::Rect sourceFrame;
        ipr::Point startCenter;
        ipr::Point stackOffset;
        double stackRotation = 0;
        bool hiddenInStack = false;
    };

    ContextMenuFlocker() = default;

    void install(
        std::vector<SecondaryPlatterHandoff> secondaryPlatters,
        const std::shared_ptr<View> &platterTransitionView,
        const std::shared_ptr<MorphingPlatterView> &primaryPlatter
    );

    std::vector<FlockedItem> items_;
    std::shared_ptr<View> badgeContainer_;
    std::shared_ptr<Label> badgeLabel_;
    double progress_ = 0;
    double progressVelocity_ = 0;
    double progressTarget_ = 0;
    bool tornDown_ = false;
};

} // namespace uiui::detail::contextMenu
