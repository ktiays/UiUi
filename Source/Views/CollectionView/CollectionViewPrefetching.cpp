//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionView/CollectionView.h"
#include "Source/Views/CollectionView/Internal/CollectionViewState.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui {

using namespace detail::collectionView;
using namespace detail::collectionView::geometry;

namespace {

constexpr double epsilon = std::numeric_limits<double>::epsilon();

// The band of 0.75 viewport just beyond the leading edge in the scroll direction.
ipr::Rect futureVisibleBounds(ipr::Point direction, ipr::Rect bounds) {
    const double width = bounds.size.width;
    const double height = bounds.size.height;
    if (std::abs(direction.x) < epsilon || std::abs(direction.y) < epsilon) {
        auto rect = bounds;
        if (direction.x > 0) {
            rect = {maxX(bounds), minY(bounds), 0.75 * width, height};
        } else if (direction.x < 0) {
            rect = {minX(bounds) - 0.75 * width, minY(bounds), 0.75 * width, height};
        }
        if (direction.y > 0) {
            rect = {minX(bounds), maxY(bounds), width, 0.75 * height};
        } else if (direction.y < 0) {
            rect = {minX(bounds), minY(bounds) - 0.75 * height, width, 0.75 * height};
        }
        return rect;
    }
    const double total = std::abs(direction.x) + std::abs(direction.y);
    double ax = std::abs(direction.x) / total;
    double ay = std::abs(direction.y) / total;
    if (ax > 5 * ay) {
        ay = 0;
    } else if (ay > 5 * ax) {
        ax = 0;
    }
    const double length = std::hypot(direction.x, direction.y);
    const ipr::Point unit{direction.x / length, direction.y / length};
    return {
        bounds.origin.x + 0.5 * width * ax * unit.x,
        bounds.origin.y + 0.5 * height * ay * unit.y,
        1.25 * width,
        1.25 * height,
    };
}

// _computePrefetchCacheValidationBoundsForPrefetchVelocity:visibleBounds:.
ipr::Rect cacheValidationBounds(ipr::Point direction, ipr::Rect bounds) {
    const auto merged = unionRect(bounds, futureVisibleBounds(direction, bounds));
    return {
        merged.origin.x - 0.25 * bounds.size.width,
        merged.origin.y - 0.25 * bounds.size.height,
        merged.size.width + 0.5 * bounds.size.width,
        merged.size.height + 0.5 * bounds.size.height,
    };
}

} // namespace

bool CollectionView::prefetchingAllowed() const {
    // A flow layout that estimates sizes never prefetches cells.
    if (!prefetchingEnabled_ || interactiveMovement_) {
        return false;
    }
    return !layout_->estimatesSizes();
}

void CollectionView::resetPrefetchState() {
    // Cached cells are reused and the outstanding prefetch requests are cancelled.
    auto &state = *prefetch_;
    const auto items = std::move(state.cacheItems);
    state.cacheItems.clear();
    for (const auto &[indexPath, item] : items) {
        if (item.cell && item.cell->updateAnimationCount_ == 0 &&
            !subviewManager_->isViewInReuseQueue(item.cell.get())) {
            reuseCell(item.cell, false);
        }
    }
    if (state.mainContext) {
        const auto context = std::move(*state.mainContext);
        state.mainContext.reset();
        if (!context.items.empty()) {
            if (const auto prefetcher = prefetchDataSource()) {
                std::vector<IndexPath> indexPaths;
                for (const auto &attributes : context.items) {
                    indexPaths.push_back(attributes->indexPath());
                }
                prefetcher->cancelPrefetchingForItemsAtIndexPaths(*this, indexPaths);
            }
        }
    }
}

std::shared_ptr<CollectionViewCell> CollectionView::takePrefetchedCell(
    const IndexPath &indexPath, const CollectionViewLayoutAttributes &attributes
) {
    // The cached-cell branch of _createVisibleViewsForSingleCategoryAttributes: a cached cell whose
    // attributes did not change is shown again without asking the data source.
    auto &cache = prefetch_->cacheItems;
    const auto found = cache.find(indexPath);
    if (found == cache.end() || !found->second.cell) {
        return nullptr;
    }
    const auto item = found->second;
    cache.erase(found);
    if (!item.attributes || !item.attributes->isEqual(attributes)) {
        reuseCell(item.cell, false);
        return nullptr;
    }
    const auto &cell = item.cell;
    if (cell->hiddenForReuse_) {
        cell->hiddenForReuse_ = false;
        View::performWithoutAnimation([&] { cell->setHidden(false); });
    }
    if (item.needsReconfigure) {
        reconfigureCell(cell, indexPath);
    }
    configureCellForDisplay(cell, indexPath);
    notifyWillDisplay(cell, CollectionElementCategory::Cell);
    return cell;
}

void CollectionView::updatePrefetchedCells(bool canPrefetch) {
    if (!prefetchingAllowed() || !dataSource()) {
        return;
    }
    auto &state = *prefetch_;
    const auto bounds = visibleBounds();
    const auto origin = bounds.origin;
    ipr::Point direction;
    if (state.lastOrigin) {
        direction = {origin.x - state.lastOrigin->x, origin.y - state.lastOrigin->y};
    }
    state.lastOrigin = origin;
    if (direction == ipr::Point{}) {
        return;
    }
    // A change of direction over 60 degrees cancels the outstanding prefetches (the integrator's
    // _resetHysteresisOnSampleThetaDiff).
    if (state.direction != ipr::Point{}) {
        const double dot = direction.x * state.direction.x + direction.y * state.direction.y;
        const double lengths =
            std::hypot(direction.x, direction.y) * std::hypot(state.direction.x, state.direction.y);
        if (lengths > 0 && dot / lengths < 0.5 && state.mainContext) {
            const auto context = std::move(*state.mainContext);
            state.mainContext.reset();
            if (const auto prefetcher = prefetchDataSource(); prefetcher && !context.items.empty()) {
                std::vector<IndexPath> indexPaths;
                for (const auto &attributes : context.items) {
                    indexPaths.push_back(attributes->indexPath());
                }
                prefetcher->cancelPrefetchingForItemsAtIndexPaths(*this, indexPaths);
            }
        }
    }
    state.direction = direction;

    // _pruneCachedPrefetchViewsForVelocity:.
    const auto keep = cacheValidationBounds(direction, bounds);
    std::vector<IndexPath> pruned;
    for (const auto &[indexPath, item] : state.cacheItems) {
        if (!item.attributes || !intersects(item.attributes->frame(), keep)) {
            pruned.push_back(indexPath);
        }
    }
    for (const auto &indexPath : pruned) {
        const auto item = state.cacheItems[indexPath];
        state.cacheItems.erase(indexPath);
        if (item.cell && item.cell->updateAnimationCount_ == 0 &&
            !subviewManager_->isViewInReuseQueue(item.cell.get())) {
            reuseCell(item.cell, false);
        }
    }

    if (!canPrefetch) {
        return;
    }
    const auto future = futureVisibleBounds(direction, bounds);
    if (!state.mainContext || state.mainContext->prefetchRect != future) {
        if (!state.mainContext || state.mainContext->items.empty()) {
            // _prefetchingContextForVisibleBounds:prefetchVector:prefetchRect:attributes:.
            PrefetchingContext context;
            context.prefetchRect = future;
            for (const auto &attributes :
                 collectionViewData_->layoutAttributesForElementsInRect(future, true)) {
                const auto &indexPath = attributes->indexPath();
                if (intersects(attributes->frame(), bounds) ||
                    subviewManager_->visibleViews().view(CollectionElementCategory::Cell, {}, indexPath) ||
                    state.cacheItems.count(indexPath)) {
                    continue;
                }
                context.items.push_back(attributes);
            }
            // _reorderPrefetchCandidates:forPrefetchVelocity:visibleBounds:.
            std::stable_sort(context.items.begin(), context.items.end(), [&](const auto &a, const auto &b) {
                const auto first = a->frame();
                const auto second = b->frame();
                if (std::abs(direction.x) < epsilon || std::abs(direction.y) < epsilon) {
                    if (direction.x > 0) {
                        return minX(first) < minX(second);
                    }
                    if (direction.x < 0) {
                        return minX(first) > minX(second);
                    }
                    if (direction.y > 0) {
                        return minY(first) < minY(second);
                    }
                    return maxY(first) > maxY(second);
                }
                const ipr::Point corner{
                    direction.x > 0 ? maxX(bounds) : minX(bounds),
                    direction.y > 0 ? maxY(bounds) : minY(bounds)
                };
                const auto distance = [&](const ipr::Rect &rect) {
                    return std::hypot(midX(rect) - corner.x, midY(rect) - corner.y);
                };
                return distance(first) < distance(second);
            });
            if (const auto prefetcher = prefetchDataSource(); prefetcher && !context.items.empty()) {
                std::vector<IndexPath> indexPaths;
                for (const auto &attributes : context.items) {
                    indexPaths.push_back(attributes->indexPath());
                }
                prefetcher->prefetchItemsAtIndexPaths(*this, indexPaths);
            }
            state.mainContext = std::move(context);
            return;
        }
    }
    // _prefetchItemsForPrefetchingContext:: one cell per pass, created hidden.
    auto &items = state.mainContext->items;
    while (!items.empty()) {
        const auto attributes = items.front();
        items.erase(items.begin());
        const auto &indexPath = attributes->indexPath();
        if (subviewManager_->visibleViews().view(CollectionElementCategory::Cell, {}, indexPath) ||
            state.cacheItems.count(indexPath) || !collectionViewData_->isIndexPathValid(indexPath)) {
            continue;
        }
        const auto cell = createPreparedCell(indexPath, attributes, false);
        cell->hiddenForReuse_ = true;
        View::performWithoutAnimation([&] { cell->setHidden(true); });
        state.cacheItems[indexPath] = {attributes, cell, false};
        break;
    }
}

} // namespace uiui
