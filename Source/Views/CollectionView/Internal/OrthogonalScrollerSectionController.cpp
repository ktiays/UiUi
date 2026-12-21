//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionView/Internal/OrthogonalScrollerSectionController.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui::detail {

// Never clips (cells keep drawing into the section's insets), does not delay content touches, and takes
// touches across the collection view's whole extent on its axis.
class OrthogonalScrollView : public ScrollView {
    public:
    class Delegate : public ScrollViewDelegate {
        public:
        explicit Delegate(OrthogonalScrollView &scrollView) : scrollView_(scrollView) {}

        void scrollViewDidScroll(ScrollView &) override {
            if (auto controller = scrollView_.controller_.lock()) {
                controller->scrollViewDidScroll(scrollView_);
            }
        }

        void scrollViewWillEndDragging(ScrollView &, ipr::Point, ipr::Point &targetContentOffset) override {
            if (auto controller = scrollView_.controller_.lock()) {
                controller->scrollViewWillEndDragging(scrollView_, targetContentOffset);
            }
        }

        private:
        OrthogonalScrollView &scrollView_;
    };

    OrthogonalScrollView(size_t section, std::weak_ptr<OrthogonalScrollerSectionController> controller)
        : section_(section), controller_(std::move(controller)),
          delegate_(std::make_shared<Delegate>(*this)) {
        setClipsToBounds(false);
        setDelaysContentTouches(false);
        setShowsHorizontalScrollIndicator(false);
        setShowsVerticalScrollIndicator(false);
    }

    using ScrollView::isScrollAnimating;
    using ScrollView::setInterpageSpacing;
    using ScrollView::setPagingOrigin;

    // The delegate is attached once the scroll view has shared ownership.
    void attachDelegate() {
        setDelegate(delegate_);
    }

    bool pointInside(ipr::Point point) const override {
        if (hitExtent_) {
            const auto &rect = *hitExtent_;
            return point.x >= rect.origin.x && point.y >= rect.origin.y &&
                   point.x < rect.origin.x + rect.size.width && point.y < rect.origin.y + rect.size.height;
        }
        return ScrollView::pointInside(point);
    }

    size_t section_;
    std::weak_ptr<OrthogonalScrollerSectionController> controller_;
    std::shared_ptr<Delegate> delegate_;
    // The hit area in the scroll view's bounds coordinates.
    std::optional<ipr::Rect> hitExtent_;
    // The content offset at the resting position without centering: the frame origin.
    ipr::Point baseOffset_;
    bool horizontal_ = true;
    bool configuring_ = false;
};

OrthogonalScrollerSectionController::OrthogonalScrollerSectionController(CollectionView &collectionView)
    : collectionView_(collectionView) {}

OrthogonalScrollerSectionController::~OrthogonalScrollerSectionController() = default;

std::optional<OrthogonalSectionDescriptor>
OrthogonalScrollerSectionController::descriptorForSection(size_t section) const {
    const auto found = descriptors_.find(section);
    if (found != descriptors_.end()) {
        return found->second;
    }
    for (const auto &descriptor : collectionView_.layout_->orthogonalSectionDescriptors()) {
        if (descriptor.section == section) {
            return descriptor;
        }
    }
    return std::nullopt;
}

bool OrthogonalScrollerSectionController::isElementInOrthogonalSection(
    const CollectionViewLayoutAttributes &attributes
) const {
    const auto &layout = collectionView_.layout_;
    const auto &indexPath = attributes.indexPath();
    if (indexPath.item == IndexPath::NotFound ||
        !layout->orthogonalScrollOffsetForSection(indexPath.section)) {
        return false;
    }
    switch (attributes.representedElementCategory()) {
        case CollectionElementCategory::Cell:
            return true;
        case CollectionElementCategory::SupplementaryView:
            return layout->supplementaryElementKindFollowsItems(attributes.representedElementKind());
        case CollectionElementCategory::DecorationView:
            return false;
    }
    return false;
}

std::shared_ptr<ScrollView>
OrthogonalScrollerSectionController::scrollViewForSection(size_t section, bool create) {
    const auto found = scrollViews_.find(section);
    if (found != scrollViews_.end()) {
        return found->second;
    }
    if (!create) {
        return nullptr;
    }
    const auto descriptor = descriptorForSection(section);
    if (!descriptor) {
        return nullptr;
    }
    auto scrollView = std::make_shared<OrthogonalScrollView>(section, weak_from_this());
    scrollView->attachDelegate();
    // Above the backgrounds (zIndex 0 and below), under everything the collection view raises.
    const auto children = collectionView_.subviews();
    size_t position = children.size();
    for (size_t index = 0; index < children.size(); ++index) {
        const auto *reusable = dynamic_cast<const CollectionReusableView *>(children[index].get());
        if (reusable && reusable->controlledZIndex_ && *reusable->controlledZIndex_ > 0) {
            position = index;
            break;
        }
    }
    collectionView_.insertSubview(scrollView, position);
    scrollViews_[section] = scrollView;
    descriptors_[section] = *descriptor;
    configure(*scrollView, *descriptor);
    return scrollView;
}

void OrthogonalScrollerSectionController::configure(
    OrthogonalScrollView &scrollView, const OrthogonalSectionDescriptor &descriptor
) {
    scrollView.configuring_ = true;
    const auto frame = descriptor.scrollViewFrame;
    const double centering = descriptor.centeringInset;
    scrollView.horizontal_ = descriptor.horizontal;
    scrollView.baseOffset_ = frame.origin;
    View::performWithoutAnimation([&] {
        scrollView.setFrame(frame);
        scrollView.setContentSize(descriptor.contentFrame.size);
        scrollView.setBounces(descriptor.bounces);
        scrollView.setAlwaysBounceHorizontal(descriptor.horizontal && descriptor.alwaysBounce);
        scrollView.setAlwaysBounceVertical(!descriptor.horizontal && descriptor.alwaysBounce);
        scrollView.setPagingEnabled(descriptor.pagingEnabled);
        scrollView.setDecelerationRate(descriptor.decelerationRate);
        // Base insets make content coordinates equal the collection view's content coordinates. Group
        // paging steps by the paging dimension: the interpage spacing takes the difference from the
        // viewport off the page size. Centered group paging moves the paging origin back by the centering
        // inset and adds the inset to both scroll-axis edges.
        ipr::Point pagingOrigin = frame.origin;
        ipr::Size interpageSpacing;
        if (descriptor.horizontal) {
            scrollView.setContentInset(
                {-frame.origin.y, -frame.origin.x + centering, 0, frame.origin.x + centering}
            );
            pagingOrigin.x -= centering;
            if (descriptor.pagingDimension > 0) {
                interpageSpacing.width = -(frame.size.width - descriptor.pagingDimension);
            }
        } else {
            scrollView.setContentInset(
                {-frame.origin.y + centering, -frame.origin.x, frame.origin.y + centering, 0}
            );
            pagingOrigin.y -= centering;
            if (descriptor.pagingDimension > 0) {
                interpageSpacing.height = -(frame.size.height - descriptor.pagingDimension);
            }
        }
        scrollView.setPagingOrigin(pagingOrigin);
        scrollView.setInterpageSpacing(interpageSpacing);
    });
    // Touches across the collection view's whole extent on the scroll axis reach the section.
    const auto bounds = scrollView.bounds();
    const auto collectionBounds = collectionView_.bounds();
    ipr::Rect extent = bounds;
    if (descriptor.horizontal) {
        extent.origin.x -= frame.origin.x - collectionBounds.origin.x;
        extent.size.width = collectionBounds.size.width;
    } else {
        extent.origin.y -= frame.origin.y - collectionBounds.origin.y;
        extent.size.height = collectionBounds.size.height;
    }
    scrollView.hitExtent_ = extent;
    // The stored offset, validated for the section's behavior; while the view scrolls, its scroll axis
    // keeps the stored offset. The view moves there, and the layout hears of a changed offset.
    auto validated = collectionView_.layout_->targetOrthogonalScrollOffset(
        descriptor.section, descriptor.contentOffset, descriptor.contentOffset
    );
    if (scrollView.isTracking() || scrollView.isDecelerating() || scrollView.isScrollAnimating()) {
        if (descriptor.horizontal) {
            validated.x = descriptor.contentOffset.x;
        } else {
            validated.y = descriptor.contentOffset.y;
        }
    }
    constexpr double epsilon = std::numeric_limits<float>::epsilon();
    const ipr::Point offset{frame.origin.x + validated.x, frame.origin.y + validated.y};
    const auto current = scrollView.contentOffset();
    if (std::abs(current.x - offset.x) >= epsilon || std::abs(current.y - offset.y) >= epsilon) {
        View::performWithoutAnimation([&] { scrollView.setContentOffset(offset); });
    }
    scrollView.configuring_ = false;
    if (std::abs(descriptor.contentOffset.x - validated.x) >= epsilon ||
        std::abs(descriptor.contentOffset.y - validated.y) >= epsilon) {
        collectionView_.layout_->setOrthogonalScrollOffset(descriptor.section, validated);
    }
}

void OrthogonalScrollerSectionController::scrollViewDidScroll(OrthogonalScrollView &scrollView) {
    if (scrollView.configuring_) {
        return;
    }
    const auto offset = scrollView.contentOffset();
    const ipr::Point relative{offset.x - scrollView.baseOffset_.x, offset.y - scrollView.baseOffset_.y};
    const auto found = descriptors_.find(scrollView.section_);
    if (found != descriptors_.end()) {
        found->second.contentOffset = relative;
    }
    collectionView_.layout_->setOrthogonalScrollOffset(scrollView.section_, relative);
}

void OrthogonalScrollerSectionController::scrollViewWillEndDragging(
    OrthogonalScrollView &scrollView, ipr::Point &targetContentOffset
) {
    const auto found = descriptors_.find(scrollView.section_);
    if (found == descriptors_.end()) {
        return;
    }
    const auto base = scrollView.baseOffset_;
    const ipr::Point proposed{targetContentOffset.x - base.x, targetContentOffset.y - base.y};
    const auto validated = collectionView_.layout_->targetOrthogonalScrollOffset(
        scrollView.section_, proposed, found->second.contentOffset
    );
    targetContentOffset = {base.x + validated.x, base.y + validated.y};
}

void OrthogonalScrollerSectionController::layoutScrollViews() {
    descriptors_.clear();
    for (const auto &descriptor : collectionView_.layout_->orthogonalSectionDescriptors()) {
        descriptors_[descriptor.section] = descriptor;
    }
    for (auto it = scrollViews_.begin(); it != scrollViews_.end();) {
        if (!descriptors_.count(it->first)) {
            // Views still inside move back to the collection view when their attributes are applied.
            it->second->removeFromSuperview();
            it = scrollViews_.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto &[section, scrollView] : scrollViews_) {
        configure(*scrollView, descriptors_.at(section));
    }
}

void OrthogonalScrollerSectionController::removeAllScrollViews() {
    for (const auto &[section, scrollView] : scrollViews_) {
        scrollView->removeFromSuperview();
    }
    scrollViews_.clear();
    descriptors_.clear();
}

std::optional<size_t> OrthogonalScrollerSectionController::firstScrollViewIndex() const {
    const auto children = collectionView_.subviews();
    for (size_t index = 0; index < children.size(); ++index) {
        if (isScrollView(children[index].get())) {
            return index;
        }
    }
    return std::nullopt;
}

bool OrthogonalScrollerSectionController::isScrollView(const View *view) const {
    return std::any_of(scrollViews_.begin(), scrollViews_.end(), [&](const auto &entry) {
        return entry.second.get() == view;
    });
}

} // namespace uiui::detail
