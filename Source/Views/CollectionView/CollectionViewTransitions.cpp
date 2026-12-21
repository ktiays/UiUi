//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionView/CollectionView.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "Source/Views/CollectionView/Internal/CollectionViewState.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>

namespace uiui {

using namespace detail::collectionView;
using namespace detail::collectionView::geometry;

// MARK: - Presentation and data source index paths

size_t CollectionView::dataSourceNumberOfSections() {
    const auto source = dataSource();
    return source ? source->numberOfSections(*this) : 0;
}

size_t CollectionView::dataSourceNumberOfItemsInSection(size_t section) {
    const auto source = dataSource();
    if (!source) {
        return 0;
    }
    const size_t count = source->numberOfItemsInSection(*this, section);
    return interactiveMovement_ ? interactiveMovement_->presentationCount(section, count) : count;
}

IndexPath CollectionView::dataSourceIndexPathForPresentationIndexPath(const IndexPath &indexPath) const {
    return interactiveMovement_ ? interactiveMovement_->dataSourceIndexPath(indexPath) : indexPath;
}

// MARK: - Layout transitions

void CollectionView::setCollectionViewLayout(
    std::shared_ptr<CollectionViewLayout> layout, bool animated, UpdateCompletion completion
) {
    if (!layout) {
        throw std::invalid_argument("CollectionView layout must not be null");
    }
    transitionToLayout(std::move(layout), animated, std::move(completion));
}

void CollectionView::transitionToLayout(
    std::shared_ptr<CollectionViewLayout> newLayout, bool animated, UpdateCompletion completion
) {
    if (newLayout == layout_) {
        return;
    }
    if (updating_) {
        throw std::logic_error("Cannot set the layout of a collection view during an update.");
    }
    const auto lifetime = shared_from_this();
    resetPrefetchState();
    newLayout->setCollectionView(lifetime);
    auto context = newLayout->makeInvalidationContext();
    context->invalidateEverything_ = true;
    context->invalidateDataSourceCounts_ = true;
    reloadDataIfNeeded();
    const auto oldLayout = layout_;

    if (!doneFirstLayout_) {
        // Never laid out: a plain swap. UIKit does not call the completion on this path.
        oldLayout->collectionView_.reset();
        layout_ = newLayout;
        collectionViewData_ = std::make_unique<CollectionViewData>(*this, layout_);
        setNeedsVisibleCellsUpdate(true, true);
        // The new layout decides whether the collection view mirrors.
        updateFlipsHorizontalAxisForView(*this);
        return;
    }

    oldLayout->transitioningToLayout_ = newLayout;
    oldLayout->prepareForTransitionToLayout(newLayout);
    newLayout->transitioningFromLayout_ = oldLayout;
    newLayout->prepareForTransitionFromLayout(oldLayout);
    auto newData = std::make_unique<CollectionViewData>(*this, newLayout);
    newData->prepareToLoadData();
    collectionViewData_->prepareToLoadData();
    updatingLayout_ = true;

    // Key item: a visible item nearest the center, preferring selected items, is centered in the new
    // layout; the result is clamped into the new content and offered to the layout and the delegate.
    auto candidates = indexPathsForVisibleItems();
    std::vector<IndexPath> selected;
    for (const auto &indexPath : candidates) {
        if (selectedIndexPaths_.count(indexPath)) {
            selected.push_back(indexPath);
        }
    }
    if (!selected.empty()) {
        candidates = selected;
    }
    const auto visible = visibleBounds();
    const ipr::Point center{midX(visible), midY(visible)};
    std::optional<IndexPath> key;
    double nearest = std::numeric_limits<double>::infinity();
    for (const auto &indexPath : candidates) {
        const auto attributes = collectionViewData_->layoutAttributesForItemAtIndexPath(indexPath);
        if (!attributes) {
            continue;
        }
        const auto itemCenter = attributes->center();
        const double distance = std::hypot(itemCenter.x - center.x, itemCenter.y - center.y);
        if (!key || distance < nearest) {
            key = indexPath;
            nearest = distance;
        }
    }
    ipr::Point origin = visible.origin;
    if (key) {
        if (const auto attributes = newData->layoutAttributesForItemAtIndexPath(*key)) {
            origin = {
                attributes->center().x - visible.size.width * 0.5,
                attributes->center().y - visible.size.height * 0.5
            };
        }
    }
    const auto content = newData->collectionViewContentRect();
    const auto clampAxis = [](double position, double length, double contentLength) {
        if (contentLength <= length) {
            return 0.0;
        }
        return std::clamp(position, 0.0, contentLength - length);
    };
    origin.x = clampAxis(origin.x, visible.size.width, content.size.width);
    origin.y = clampAxis(origin.y, visible.size.height, content.size.height);
    const auto inset = adjustedContentInset();
    ipr::Point proposed = candidates.empty() ? ipr::Point{-inset.left_, -inset.top_}
                                             : ipr::Point{origin.x - inset.left_, origin.y - inset.top_};
    // The proposal is expressed in the new layout: clamp against its content size.
    std::swap(collectionViewData_, newData);
    proposed = newLayout->targetContentOffsetForProposedContentOffset(proposed);
    std::swap(collectionViewData_, newData);
    if (const auto observer = delegate()) {
        if (const auto target = observer->targetContentOffsetForProposedContentOffset(*this, proposed)) {
            proposed = *target;
        }
    }

    // Pair the old and new attributes of displayed and newly visible elements by category, kind and
    // index path; initial and final appearance attributes are not consulted on this path.
    struct Pair {
        std::shared_ptr<CollectionViewLayoutAttributes> previous;
        std::shared_ptr<CollectionViewLayoutAttributes> next;
        std::shared_ptr<CollectionReusableView> view;
    };

    using Key = std::tuple<CollectionElementCategory, std::string, IndexPath>;
    std::map<Key, Pair> pairs;
    const auto query = [](CollectionViewLayout &layout,
                          CollectionElementCategory category,
                          const std::string &kind,
                          const IndexPath &indexPath) {
        switch (category) {
            case CollectionElementCategory::Cell:
                return layout.layoutAttributesForItemAtIndexPath(indexPath);
            case CollectionElementCategory::SupplementaryView:
                return layout.layoutAttributesForSupplementaryViewOfKind(kind, indexPath);
            case CollectionElementCategory::DecorationView:
                return layout.layoutAttributesForDecorationViewOfKind(kind, indexPath);
        }
        return std::shared_ptr<CollectionViewLayoutAttributes>();
    };
    const ipr::Rect target{proposed.x, proposed.y, visible.size.width, visible.size.height};
    for (const auto &attributes : newData->layoutAttributesForElementsInRect(target)) {
        const auto category = attributes->representedElementCategory();
        const auto &kind = attributes->representedElementKind();
        const auto &indexPath = attributes->indexPath();
        pairs[{category, kind, indexPath}] = {
            query(*oldLayout, category, kind, indexPath), attributes, nullptr
        };
    }
    subviewManager_->visibleViews().enumerate([&](CollectionElementCategory category,
                                                  const std::string &kind,
                                                  const IndexPath &indexPath,
                                                  const auto &view) {
        auto &pair = pairs[{category, kind, indexPath}];
        pair.previous = view->layoutAttributes() ? view->layoutAttributes()
                                                 : query(*oldLayout, category, kind, indexPath);
        if (!pair.next) {
            pair.next = query(*newLayout, category, kind, indexPath);
        }
        pair.view = view;
    });
    // Elements that only exist in the new layout appear at their new attributes.
    View::performWithoutAnimation([&] {
        for (auto &[key, pair] : pairs) {
            if (pair.view || !pair.next || pair.next->isHidden()) {
                continue;
            }
            const auto &[category, kind, indexPath] = key;
            std::swap(collectionViewData_, newData);
            try {
                pair.view = category == CollectionElementCategory::Cell
                                ? createPreparedCell(indexPath, pair.next, true)
                            : category == CollectionElementCategory::SupplementaryView
                                ? createPreparedSupplementaryView(pair.next)
                                : createDecorationView(pair.next);
            } catch (...) {
                std::swap(collectionViewData_, newData);
                updatingLayout_ = false;
                throw;
            }
            std::swap(collectionViewData_, newData);
            subviewManager_->visibleViews().setView(pair.view, category, kind, indexPath);
        }
    });
    for (const auto &view : subviewManager_->visibleViews().allViews()) {
        view->willTransitionFromLayout(oldLayout, newLayout);
    }

    const auto apply = [&, proposed] {
        auto rect = bounds();
        rect.origin = proposed;
        ScrollView::setContentSize(newData->collectionViewContentRect().size);
        View::setBounds(rect);
        for (auto &[key, pair] : pairs) {
            if (!pair.view) {
                continue;
            }
            ++pair.view->updateAnimationCount_;
            auto end = pair.next;
            if (!end && pair.previous) {
                end = pair.previous->copy();
                end->setAlpha(0);
            }
            if (end) {
                applyLayoutAttributes(end, pair.view);
            }
        }
        layout_ = newLayout;
        collectionViewData_ = std::move(newData);
        // The new layout decides whether the collection view mirrors.
        updateFlipsHorizontalAxisForView(*this);
        newLayout->finalizeLayoutTransition();
        oldLayout->finalizeLayoutTransition();
    };
    auto views = std::make_shared<std::vector<std::shared_ptr<CollectionReusableView>>>();
    for (const auto &[key, pair] : pairs) {
        if (pair.view) {
            views->push_back(pair.view);
        }
    }
    const auto weak = std::weak_ptr<CollectionView>(lifetime);
    auto finish = [weak, oldLayout, newLayout, views, completion = std::move(completion)](bool finished) {
        const auto view = weak.lock();
        if (!view) {
            return;
        }
        for (const auto &reusable : view->subviewManager_->visibleViews().allViews()) {
            reusable->didTransitionFromLayout(oldLayout, newLayout);
        }
        for (const auto &reusable : *views) {
            if (reusable->updateAnimationCount_ > 0) {
                --reusable->updateAnimationCount_;
            }
        }
        oldLayout->transitioningToLayout_.reset();
        newLayout->transitioningFromLayout_.reset();
        if (oldLayout != view->layout_) {
            oldLayout->collectionView_.reset();
        }
        view->setNeedsVisibleCellsUpdate(true, true);
        if (completion) {
            completion(finished);
        }
    };
    if (animated && detail::ViewAnimationState::areAnimationsEnabled()) {
        // The default ease-in-out curve.
        View::animate(0.3, 0, AnimationOptions(AnimationCurve::EaseInOut), apply, std::move(finish));
    } else {
        View::performWithoutAnimation(apply);
        finish(true);
    }
    updatingLayout_ = false;
}

// MARK: - Interactive movement

bool CollectionView::beginInteractiveMovementForItemAtIndexPath(const IndexPath &indexPath) {
    // Only when the data source allows the move; the item then follows
    // updateInteractiveMovementTargetPosition.
    const auto lifetime = shared_from_this();
    reloadDataIfNeeded();
    if (interactiveMovement_ || !collectionViewData_->isIndexPathValid(indexPath)) {
        return false;
    }
    const auto source = dataSource();
    if (!source || !source->canMoveItemAtIndexPath(*this, indexPath)) {
        return false;
    }
    layoutIfNeeded();
    resetPrefetchState();
    auto movement = std::make_unique<InteractiveMovement>();
    movement->originalIndexPath = indexPath;
    movement->currentIndexPath = indexPath;
    movement->cell = cellForItemAtIndexPath(indexPath);
    if (movement->cell) {
        movement->targetPosition = movement->cell->center();
    }
    interactiveMovement_ = std::move(movement);
    return true;
}

void CollectionView::updateInteractiveMovementTargetPosition(ipr::Point targetPosition) {
    // A change of target index path becomes a tentative move of the displayed model; the data source is
    // not told until the movement ends.
    if (!interactiveMovement_) {
        return;
    }
    const auto lifetime = shared_from_this();
    auto &movement = *interactiveMovement_;
    const auto previousPosition = movement.targetPosition;
    movement.targetPosition = targetPosition;
    auto target =
        layout_->targetIndexPathForInteractivelyMovingItem(movement.currentIndexPath, targetPosition);
    if (target) {
        if (const auto observer = delegate()) {
            if (const auto retargeted = observer->targetIndexPathForMoveFromItemAtIndexPath(
                    *this, movement.originalIndexPath, *target
                )) {
                target = retargeted;
            }
        }
    }
    const auto previous = movement.currentIndexPath;
    if (target && *target != previous && collectionViewData_->isIndexPathValid(*target) &&
        (target->section == previous.section ||
         target->item <= collectionViewData_->numberOfItemsInSection(target->section))) {
        movement.translating = true;
        auto context = layout_->invalidationContextForInteractivelyMovingItems(
            {*target}, targetPosition, {previous}, previousPosition
        );
        View::performWithoutAnimation([&] { layoutIfNeeded(); });
        performingInternalBatchUpdates_ = true;
        try {
            performBatchUpdates([&] {
                movement.currentIndexPath = *target;
                moveItemAtIndexPath(previous, *target);
            });
        } catch (...) {
            performingInternalBatchUpdates_ = false;
            throw;
        }
        performingInternalBatchUpdates_ = false;
        if (context) {
            layout_->invalidateLayoutWithContext(context);
        }
    }
    if (movement.cell) {
        if (const auto attributes = layout_->layoutAttributesForInteractivelyMovingItemAtIndexPath(
                movement.currentIndexPath, targetPosition
            )) {
            View::performWithoutAnimation([&] {
                applyLayoutAttributes(attributes, movement.cell, true, true);
            });
        }
    }
}

void CollectionView::endInteractiveMovement() {
    // The data source moves the item once, from its original to its final index path, and the item settles
    // into place.
    if (!interactiveMovement_) {
        return;
    }
    const auto lifetime = shared_from_this();
    const auto movement = std::move(interactiveMovement_);
    interactiveMovement_.reset();
    if (movement->originalIndexPath != movement->currentIndexPath) {
        if (const auto source = dataSource()) {
            source->moveItemAtIndexPath(*this, movement->originalIndexPath, movement->currentIndexPath);
        }
    }
    auto context = layout_->invalidationContextForEndingInteractiveMovementOfItems(
        {movement->currentIndexPath}, {movement->originalIndexPath}, false
    );
    context->invalidateItemsAtIndexPaths({movement->currentIndexPath});
    layout_->invalidateLayoutWithContext(context);
    if (movement->cell) {
        const auto attributes =
            collectionViewData_->layoutAttributesForItemAtIndexPath(movement->currentIndexPath);
        if (attributes) {
            View::animateSpring(0.3, 0, 0, 0, {}, [&] {
                applyLayoutAttributes(attributes, movement->cell, true, true);
            });
        }
    }
    setNeedsVisibleCellsUpdate(true, true);
}

void CollectionView::cancelInteractiveMovement() {
    // The item returns to its original index path and the data source is not asked.
    if (!interactiveMovement_) {
        return;
    }
    const auto lifetime = shared_from_this();
    auto &movement = *interactiveMovement_;
    const auto current = movement.currentIndexPath;
    const auto original = movement.originalIndexPath;
    const auto cell = movement.cell;
    if (current != original && !reloading_) {
        performingInternalBatchUpdates_ = true;
        try {
            performBatchUpdates([&] {
                movement.currentIndexPath = original;
                moveItemAtIndexPath(current, original);
            });
        } catch (...) {
            performingInternalBatchUpdates_ = false;
            interactiveMovement_.reset();
            throw;
        }
        performingInternalBatchUpdates_ = false;
    }
    interactiveMovement_.reset();
    auto context =
        layout_->invalidationContextForEndingInteractiveMovementOfItems({original}, {current}, true);
    layout_->invalidateLayoutWithContext(context);
    if (cell && !reloading_) {
        if (const auto attributes = collectionViewData_->layoutAttributesForItemAtIndexPath(original)) {
            View::animateSpring(0.3, 0, 0, 0, {}, [&] {
                applyLayoutAttributes(attributes, cell, true, true);
            });
        }
    }
    setNeedsVisibleCellsUpdate(true, true);
}

} // namespace uiui
