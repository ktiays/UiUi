//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Controllers/NavigationController/Internal/LargeTitleView.h"
#include "UiUi/Controllers/NavigationController/NavigationController.h"
#include <algorithm>

namespace uiui::detail::navigationController {
void LargeTitleView::setTitle(const std::string &title) {
    if (!label_) {
        setUserInteractionEnabled(false);
        label_ = std::make_shared<Label>();
        // The navigation bar's large title attributes: the large title style in bold, labelColor.
        label_->setFont(Font::preferredFont(FontTextStyle::LargeTitle).withWeight(FontWeight::Bold));
        label_->setAdjustsFontForContentSizeCategory(true);
        addSubview(label_);
    }
    label_->setText(title);
    setNeedsLayout();
}

std::string LargeTitleView::title() const {
    return label_ ? label_->text() : std::string();
}

void LargeTitleView::setLeadingMargin(double margin) {
    if (margin == leadingMargin_) {
        return;
    }
    leadingMargin_ = margin;
    setNeedsLayout();
}

double LargeTitleView::restingHeight(const TraitCollection &traits) {
    const std::string title = label_ ? label_->text() : std::string();
    const RestingHeightKey key{title, traits.preferredContentSizeCategory, traits.displayScale};
    if (restingHeightKey_ == key) {
        return restingHeight_;
    }
    const auto measuring = std::make_shared<Label>();
    measuring->setTraitOverrides(traits);
    measuring->setAdjustsFontForContentSizeCategory(true);
    measuring->setFont(Font::preferredFont(FontTextStyle::LargeTitle).withWeight(FontWeight::Bold));
    measuring->setText(title.empty() ? "Back" : title);
    const auto size = measuring->sizeThatFits({0, 0});
    measuring->setFrame({0, 0, size.width, size.height});
    const double textHeight = size.height;
    const double firstBaseline = measuring->firstBaselineOffsetFromTop();
    const double baselineFromBottom = textHeight - measuring->lastBaselineOffsetFromTop();
    // The text plus what puts the baseline 16 points above the row's bottom and at least 36 points below
    // its top.
    constexpr double baselineToBottom = 16;
    constexpr double baselineToTop = 36;
    restingHeight_ = textHeight + std::max(0.0, baselineToBottom - baselineFromBottom) +
                     std::max(0.0, baselineToTop - firstBaseline);
    restingHeightKey_ = key;
    return restingHeight_;
}

void LargeTitleView::layoutSubviews() {
    View::layoutSubviews();
    if (!label_) {
        return;
    }
    const auto size = bounds().size;
    const double width = std::max(0.0, size.width - 2 * leadingMargin_);
    const auto fitting = label_->sizeThatFits({width, 0});
    // Position the large title label at the leading margin inside the 52-point title row.
    label_->setFrame({leadingMargin_, 0, std::min(width, fitting.width), fitting.height});
    const double baseline = size.height - 16;
    // The title starts at the leading margin: the right one in a right-to-left layout.
    const double labelWidth = std::min(width, fitting.width);
    const bool reverse = effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    label_->setFrame(
        {reverse ? size.width - leadingMargin_ - labelWidth : leadingMargin_,
         baseline - label_->firstBaselineOffsetFromTop(),
         labelWidth,
         fitting.height}
    );
}

void LargeTitleScrollObserver::scrollViewDidScroll(ScrollView &scrollView) {
    // _observeScrollViewDidScroll:topLayoutType:: the bar follows the content, then the top item takes its
    // scroll edge progress.
    if (auto navigation = navigation_.lock()) {
        navigation->largeTitleScrollViewDidScroll(scrollView);
        const auto top = navigation->topViewController();
        if (top && navigation->largeTitleScrollView_.lock().get() == &scrollView) {
            navigation->updateManualScrollEdgeAppearanceProgress(scrollView, *top->navigationItem());
        }
    }
}

void LargeTitleScrollObserver::scrollViewWillEndDragging(
    ScrollView &scrollView, ipr::Point, ipr::Point &target
) {
    if (auto navigation = navigation_.lock()) {
        navigation->largeTitleScrollViewWillEndDragging(scrollView, target);
    }
}

// _observeScrollViewWillBeginDragging: and the ends of dragging and deceleration bracket the
// interactive scroll, during which the bar follows the content 1:1.
void LargeTitleScrollObserver::scrollViewWillBeginDragging(ScrollView &scrollView) {
    if (auto navigation = navigation_.lock()) {
        navigation->setLargeTitleInteractiveScroll(scrollView, true);
    }
}

void LargeTitleScrollObserver::scrollViewDidEndDecelerating(ScrollView &scrollView) {
    if (auto navigation = navigation_.lock()) {
        navigation->setLargeTitleInteractiveScroll(scrollView, false);
    }
}

void LargeTitleScrollObserver::scrollViewDidEndDragging(ScrollView &scrollView, bool willDecelerate) {
    if (auto navigation = navigation_.lock(); navigation && !willDecelerate) {
        navigation->setLargeTitleInteractiveScroll(scrollView, false);
    }
}

EdgeInsets LargeTitleScrollObserver::revealableContentPaddingForObservedScrollView(
    ScrollView &scrollView, bool includeContentWithCollapsedAffinity
) {
    const auto navigation = navigation_.lock();
    return navigation ? navigation->revealableContentPaddingForObservedScrollView(
                            scrollView, includeContentWithCollapsedAffinity
                        )
                      : EdgeInsets{};
}

EdgeInsets LargeTitleScrollObserver::collapsableContentPaddingForObservedScrollView(ScrollView &scrollView) {
    const auto navigation = navigation_.lock();
    return navigation ? navigation->collapsableContentPaddingForObservedScrollView(scrollView) : EdgeInsets{};
}
} // namespace uiui::detail::navigationController
