//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include <memory>
#include <string>

namespace uiui::detail::glass {
class GlassGroupView;
}

namespace uiui::detail::contextMenu {
// The window-level container a liquid morph draws into. It passes touches through, holds a position-
// tracking view with a kick view inside it, and is never drawn in place: two ReparentingViews show it. The
// kick view holds the morph's glass group (z −1, live) and AnimationKit's lensing layer above it.
class MorphAnimationContainerView final : public View {
    public:
    static std::shared_ptr<MorphAnimationContainerView> create();

    ~MorphAnimationContainerView() override;

    void setName(const std::string &name);

    const std::shared_ptr<View> &positionTrackingView() const {
        return positionTrackingView_;
    }

    const std::shared_ptr<View> &kickView() const {
        return kickView_;
    }

    // The glass group the morph's SDF elements join.
    const std::shared_ptr<glass::GlassGroupView> &glassView() const {
        return glass_;
    }

    std::shared_ptr<View> hitTest(ipr::Point point) override;

    protected:
    void layoutSubviews() override;

    private:
    MorphAnimationContainerView();

    void buildHierarchy();

    std::shared_ptr<View> positionTrackingView_;
    std::shared_ptr<View> kickView_;
    std::shared_ptr<glass::GlassGroupView> glass_;
};
} // namespace uiui::detail::contextMenu
