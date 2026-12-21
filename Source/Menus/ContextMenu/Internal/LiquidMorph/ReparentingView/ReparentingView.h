//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/View.h"
#include <memory>

namespace ipr {
class OpacityPairFilter;
class PortalLayer;
} // namespace ipr

namespace uiui::detail::contextMenu {
// Shows a liquid morph's window-level container inside another view's hierarchy through a portal that
// hides the container in place. One exists per container a morph item lives in (the bar's platter host,
// the menu view); the context cross-fades them.
class ReparentingView final : public View {
    public:
    // The initializer over a source view.
    static std::shared_ptr<ReparentingView> create(const std::shared_ptr<View> &source);

    ~ReparentingView() override;

    std::shared_ptr<View> sourceView() const {
        return source_.lock();
    }

    const std::shared_ptr<ipr::PortalLayer> &portal() const {
        return portal_;
    }

    // -hitTest:withEvent: asks the portal while user interaction is enabled, and the portal forwards client
    // hit testing to its source view.
    std::shared_ptr<View> hitTest(ipr::Point point) override;

    protected:
    void layoutSubviews() override;

    private:
    ReparentingView() = default;

    // Filters = [opacityPair] with inputAmount 0.
    void configureFilters();

    std::weak_ptr<View> source_;
    std::shared_ptr<ipr::PortalLayer> portal_;
    std::shared_ptr<ipr::OpacityPairFilter> opacityPair_;
};
} // namespace uiui::detail::contextMenu
