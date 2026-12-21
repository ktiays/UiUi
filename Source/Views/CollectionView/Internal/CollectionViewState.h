//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Views/CollectionView/Internal/CollectionViewData.h"
#include "Source/Views/CollectionView/Internal/CollectionViewUpdate.h"
#include "Source/Views/CollectionView/Internal/SubviewManager.h"
#include "UiUi/Animation/VelocityIntegrator/VelocityIntegrator.h"
#include "UiUi/Views/CollectionView/CollectionView.h"
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace uiui {

namespace detail::collectionView {

// One view animation of a batch update, UICollectionViewAnimation: the view animates to its final
// attributes inside the update's animation, and a deleted view is reused when it finishes.
struct ViewAnimation {
    std::shared_ptr<CollectionReusableView> view;
    CollectionElementCategory category = CollectionElementCategory::Cell;
    std::shared_ptr<CollectionViewLayoutAttributes> finalAttributes;
    bool deleteAfterAnimation = false;
    bool updateZIndexAfterAnimation = false;
};

struct PrefetchItem {
    std::shared_ptr<CollectionViewLayoutAttributes> attributes;
    std::shared_ptr<CollectionViewCell> cell;
    bool needsReconfigure = false;
};

} // namespace detail::collectionView

// The animation context of one batch update (UIViewAnimationContext): the view animations, the
// number of animations still running and the client's completion.
struct CollectionView::UpdateAnimationContext {
    std::vector<detail::collectionView::ViewAnimation> animations;
    size_t runningCount = 0;
    bool finished = true;
    UpdateCompletion completion;
    // Views visible before the update that no animation covers.
    std::vector<std::shared_ptr<CollectionReusableView>> previouslyVisibleViews;
};

namespace detail::collectionView {

struct PrefetchingContext {
    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> items;
    ipr::Rect prefetchRect;
};

} // namespace detail::collectionView

// Prefetching: the cell cache (_prefetchCacheItems) and the main prefetching context. UIKit derives
// the scroll direction from a velocity integrator over the visible bounds; only its direction and
// whether it is zero matter, so the direction of the last bounds change serves here.
struct CollectionView::PrefetchState {
    std::map<IndexPath, detail::collectionView::PrefetchItem> cacheItems;
    std::optional<detail::collectionView::PrefetchingContext> mainContext;
    std::optional<ipr::Point> lastOrigin;
    ipr::Point direction;
};

// Legacy interactive movement (beginInteractiveMovementForItemAtIndexPath:). While an item moves, the
// displayed model differs from the data source by that one move: the item at `originalIndexPath` in the
// data source is displayed at `currentIndexPath`.
struct CollectionView::InteractiveMovement {
    IndexPath originalIndexPath;
    IndexPath currentIndexPath;
    ipr::Point targetPosition;
    std::shared_ptr<CollectionViewCell> cell;
    bool translating = true;

    // The data source index path of a displayed index path.
    IndexPath dataSourceIndexPath(const IndexPath &presentation) const {
        if (!translating || presentation.item == IndexPath::NotFound) {
            return presentation;
        }
        if (presentation == currentIndexPath) {
            return originalIndexPath;
        }
        auto result = presentation;
        if (result.section == currentIndexPath.section && result.item > currentIndexPath.item) {
            --result.item;
        }
        if (result.section == originalIndexPath.section && result.item >= originalIndexPath.item) {
            ++result.item;
        }
        return result;
    }

    // The displayed index path of a data source index path.
    IndexPath presentationIndexPath(const IndexPath &dataSource) const {
        if (!translating || dataSource.item == IndexPath::NotFound) {
            return dataSource;
        }
        if (dataSource == originalIndexPath) {
            return currentIndexPath;
        }
        auto result = dataSource;
        if (result.section == originalIndexPath.section && result.item > originalIndexPath.item) {
            --result.item;
        }
        if (result.section == currentIndexPath.section && result.item >= currentIndexPath.item) {
            ++result.item;
        }
        return result;
    }

    // The displayed item count of a section given its data source count.
    size_t presentationCount(size_t section, size_t count) const {
        if (!translating || originalIndexPath.section == currentIndexPath.section) {
            return count;
        }
        if (section == originalIndexPath.section) {
            return count - 1;
        }
        if (section == currentIndexPath.section) {
            return count + 1;
        }
        return count;
    }
};

} // namespace uiui
