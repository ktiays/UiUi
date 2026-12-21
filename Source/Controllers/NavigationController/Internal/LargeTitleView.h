//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/Label/Label.h"
#include "UiUi/Views/ScrollView/ScrollView.h"

namespace uiui {
class NavigationController;
}

namespace uiui::detail::navigationController {
// A row the navigation controller places in its top controller's content scroll view, just above the
// content, so the title scrolls with it. The title's baseline sits 16 points above the row's bottom.
class LargeTitleView final : public View {
    public:
    void setTitle(const std::string &title);

    std::string title() const;

    void setLeadingMargin(double margin);

    // 52 points for the default text size.
    double restingHeight(const TraitCollection &traits);

    protected:
    void layoutSubviews() override;

    private:
    std::shared_ptr<Label> label_;
    double leadingMargin_ = 16;

    // The title, text size and scale the resting height was last computed for (_restingHeightCache).
    struct RestingHeightKey {
        std::string title;
        ContentSizeCategory category;
        double displayScale;

        bool operator==(const RestingHeightKey &) const = default;
    };

    std::optional<RestingHeightKey> restingHeightKey_;
    double restingHeight_ = 0;
};

// Follows the content scroll view for the navigation controller.
class LargeTitleScrollObserver final : public ScrollViewDelegate {
    public:
    explicit LargeTitleScrollObserver(std::weak_ptr<NavigationController> navigation)
        : navigation_(std::move(navigation)) {}

    void scrollViewDidScroll(ScrollView &scrollView) override;

    void scrollViewWillBeginDragging(ScrollView &scrollView) override;

    void scrollViewWillEndDragging(ScrollView &scrollView, ipr::Point velocity, ipr::Point &target) override;

    void scrollViewDidEndDecelerating(ScrollView &scrollView) override;

    void scrollViewDidEndDragging(ScrollView &scrollView, bool willDecelerate) override;

    EdgeInsets revealableContentPaddingForObservedScrollView(
        ScrollView &scrollView, bool includeContentWithCollapsedAffinity
    ) override;

    EdgeInsets collapsableContentPaddingForObservedScrollView(ScrollView &scrollView) override;

    private:
    std::weak_ptr<NavigationController> navigation_;
};
} // namespace uiui::detail::navigationController
