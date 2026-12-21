//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionView/CollectionViewLayout.h"
#include "UiUi/Views/CollectionView/CollectionView.h"
#include "Source/Views/CollectionView/Internal/CollectionViewState.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include <algorithm>

namespace uiui {
std::optional<Color> CollectionViewLayout::defaultBackgroundColor() const {
    return std::nullopt;
}

using namespace detail::collectionView;

// MARK: - CollectionViewLayoutInvalidationContext

void CollectionViewLayoutInvalidationContext::invalidateItemsAtIndexPaths(
    const std::vector<IndexPath> &indexPaths
) {
    invalidatedItems_.insert(indexPaths.begin(), indexPaths.end());
}

void CollectionViewLayoutInvalidationContext::invalidateSupplementaryElementsOfKind(
    const std::string &elementKind, const std::vector<IndexPath> &indexPaths
) {
    if (elementKind.empty() || indexPaths.empty()) {
        return;
    }
    invalidatedSupplementaries_[elementKind].insert(indexPaths.begin(), indexPaths.end());
}

void CollectionViewLayoutInvalidationContext::invalidateDecorationElementsOfKind(
    const std::string &elementKind, const std::vector<IndexPath> &indexPaths
) {
    if (indexPaths.empty()) {
        return;
    }
    invalidatedDecorations_[elementKind].insert(indexPaths.begin(), indexPaths.end());
}

bool CollectionViewLayoutInvalidationContext::requiresFullCacheInvalidation() const {
    using Intent = CollectionViewLayoutInvalidationIntent;
    if (invalidateEverything_) {
        return true;
    }
    switch (intent_) {
        case Intent::SizeChange:
        case Intent::PreferredAttributes:
        case Intent::InsetsChanges:
        case Intent::Update:
        case Intent::RefreshVisibleElementAttributes:
        case Intent::ScrollViewAdjustments:
        case Intent::TraitsOrObservationChanges:
            return true;
        case Intent::DeferredWork:
            return false;
        default:
            return !hasSpecificInvalidations();
    }
}

// MARK: - CollectionViewLayout

CollectionViewLayout::CollectionViewLayout() = default;

CollectionViewLayout::~CollectionViewLayout() = default;

void CollectionViewLayout::setCollectionView(const std::shared_ptr<CollectionView> &collectionView) {
    collectionView_ = collectionView;
}

UserInterfaceLayoutDirection CollectionViewLayout::developmentLayoutDirection() const {
    return UserInterfaceLayoutDirection::LeftToRight;
}

bool CollectionViewLayout::flipsHorizontallyInOppositeLayoutDirection() const {
    return false;
}

bool CollectionViewLayout::wantsRightToLeftHorizontalMirroringIfNeeded() const {
    if (!wantsRightToLeftHorizontalMirroringIfNeeded_) {
        // UICollectionViewLayoutCommonInit.
        wantsRightToLeftHorizontalMirroringIfNeeded_ = flipsHorizontallyInOppositeLayoutDirection();
    }
    return *wantsRightToLeftHorizontalMirroringIfNeeded_;
}

void CollectionViewLayout::setWantsRightToLeftHorizontalMirroringIfNeeded(bool wants) {
    wantsRightToLeftHorizontalMirroringIfNeeded_ = wants;
}

void CollectionViewLayout::invalidateLayout() {
    if (invalidationContext_) {
        invalidateLayoutWithContext(invalidationContext_);
    } else {
        invalidateLayoutWithContext(makeInvalidationContext());
    }
}

void CollectionViewLayout::invalidateLayoutUsingContext(
    const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context
) {
    const auto previous = std::exchange(invalidationContext_, context);
    try {
        invalidateLayout();
    } catch (...) {
        invalidationContext_ = previous;
        throw;
    }
    invalidationContext_ = previous;
}

void CollectionViewLayout::invalidateLayoutWithContext(
    const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context
) {
    if (const auto view = collectionView(); view && context) {
        view->invalidateLayoutWithContext(context);
    }
}

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewLayout::makeInvalidationContext() const {
    return std::make_shared<CollectionViewLayoutInvalidationContext>();
}

void CollectionViewLayout::registerDecorationView(
    const std::string &elementKind, DecorationViewFactory factory
) {
    if (!factory) {
        decorationViewFactories_.erase(elementKind);
        return;
    }
    decorationViewFactories_[elementKind] = std::move(factory);
}

std::shared_ptr<CollectionReusableView>
CollectionViewLayout::makeDecorationView(const std::string &elementKind) const {
    const auto found = decorationViewFactories_.find(elementKind);
    return found == decorationViewFactories_.end() ? nullptr : found->second();
}

void CollectionViewLayout::prepareLayout() {}

ipr::Size CollectionViewLayout::collectionViewContentSize() {
    return {};
}

std::vector<std::shared_ptr<CollectionViewLayoutAttributes>>
CollectionViewLayout::layoutAttributesForElementsInRect(ipr::Rect) {
    return {};
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::layoutAttributesForItemAtIndexPath(const IndexPath &) {
    return nullptr;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::layoutAttributesForSupplementaryViewOfKind(const std::string &, const IndexPath &) {
    return nullptr;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::layoutAttributesForDecorationViewOfKind(const std::string &, const IndexPath &) {
    return nullptr;
}

ipr::Point CollectionViewLayout::targetContentOffsetForProposedContentOffset(
    ipr::Point proposedContentOffset, ipr::Point
) {
    return proposedContentOffset;
}

ipr::Point
CollectionViewLayout::targetContentOffsetForProposedContentOffset(ipr::Point proposedContentOffset) {
    // Clamps the coordinate along the layout axis to the valid offsets for the layout's content size.
    const auto view = collectionView();
    const auto axis = layoutAxis();
    if (!view || axis == CollectionViewLayoutAxis::None) {
        return proposedContentOffset;
    }
    const auto content = collectionViewContentSize();
    const auto inset = view->adjustedContentInset();
    const auto size = view->bounds().size;
    if (axis == CollectionViewLayoutAxis::Vertical) {
        const double minimum = -inset.top_;
        const double maximum = std::max(minimum, content.height + inset.bottom_ - size.height);
        proposedContentOffset.y = std::clamp(proposedContentOffset.y, minimum, maximum);
    } else {
        const double minimum = -inset.left_;
        const double maximum = std::max(minimum, content.width + inset.right_ - size.width);
        proposedContentOffset.x = std::clamp(proposedContentOffset.x, minimum, maximum);
    }
    return proposedContentOffset;
}

bool CollectionViewLayout::shouldInvalidateLayoutForBoundsChange(ipr::Rect) {
    return false;
}

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewLayout::invalidationContextForBoundsChange(ipr::Rect) {
    return makeInvalidationContext();
}

bool CollectionViewLayout::shouldInvalidateLayoutForPreferredLayoutAttributes(
    const std::shared_ptr<CollectionViewLayoutAttributes> &,
    const std::shared_ptr<CollectionViewLayoutAttributes> &
) {
    return false;
}

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewLayout::invalidationContextForPreferredLayoutAttributes(
    const std::shared_ptr<CollectionViewLayoutAttributes> &,
    const std::shared_ptr<CollectionViewLayoutAttributes> &
) {
    auto context = makeInvalidationContext();
    context->intent_ = CollectionViewLayoutInvalidationIntent::PreferredAttributes;
    return context;
}

void CollectionViewLayout::prepareForAnimatedBoundsChange(ipr::Rect) {}

void CollectionViewLayout::finalizeAnimatedBoundsChange() {}

void CollectionViewLayout::prepareForCollectionViewUpdates(const std::vector<CollectionViewUpdateItem> &) {}

void CollectionViewLayout::finalizeCollectionViewUpdates() {}

void CollectionViewLayout::prepareForCollectionViewUpdates(
    const std::vector<CollectionViewUpdateItem> &updateItems,
    const CollectionViewUpdate &update,
    bool animated
) {
    currentUpdate_ = &update;
    const auto view = collectionView();
    auto &newModel = update.newModel();
    auto &oldModel = update.oldModel();
    if (animated && view) {
        const auto &visible = view->subviewManager_->visibleViews();
        for (const auto &item : updateItems) {
            if (item.isSectionOperation()) {
                continue;
            }
            if (item.updateAction() == CollectionUpdateAction::Insert) {
                const auto &indexPath = *item.indexPathAfterUpdate();
                if (const auto attributes = newModel.layoutAttributesForItemAtIndexPath(indexPath)) {
                    auto initial = attributes->copy();
                    initial->setAlpha(0);
                    initialAnimationAttributes_[{CollectionElementCategory::Cell, {}, indexPath}] = initial;
                }
            } else if (item.updateAction() == CollectionUpdateAction::Delete ||
                       item.updateAction() == CollectionUpdateAction::Reload) {
                const auto &indexPath = *item.indexPathBeforeUpdate();
                const auto cell = visible.view(CollectionElementCategory::Cell, {}, indexPath);
                if (cell && cell->layoutAttributes()) {
                    auto final = cell->layoutAttributes()->copy();
                    final->setAlpha(0);
                    finalAnimationAttributes_[{CollectionElementCategory::Cell, {}, indexPath}] = final;
                }
            }
        }
    }
    // Every cached supplementary and decoration element of an inserted or deleted section is inserted or
    // deleted with it.
    const auto record = [](const std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> &elements,
                           const std::set<size_t> &sections,
                           std::map<std::string, std::vector<IndexPath>> &supplementaries,
                           std::map<std::string, std::vector<IndexPath>> &decorations) {
        for (const auto &element : elements) {
            const auto &indexPath = element->indexPath();
            if (indexPath.item == IndexPath::NotFound || !sections.count(indexPath.section)) {
                continue;
            }
            auto &target =
                element->representedElementCategory() == CollectionElementCategory::SupplementaryView
                    ? supplementaries
                    : decorations;
            target[element->representedElementKind()].push_back(indexPath);
        }
    };
    record(
        oldModel.existingAuxiliaryLayoutAttributes(),
        update.deletedSections(),
        deletedSupplementaryIndexPaths_,
        deletedDecorationIndexPaths_
    );
    record(
        newModel.existingAuxiliaryLayoutAttributes(),
        update.insertedSections(),
        insertedSupplementaryIndexPaths_,
        insertedDecorationIndexPaths_
    );
    prepareForCollectionViewUpdates(updateItems);
    const_cast<CollectionViewUpdate &>(update).computeAuxiliaryUpdates(*this);
    if (!animated || !view) {
        return;
    }
    // Moving elements: the initial attributes of a displayed view are its current ones, keyed by its
    // new index path; the final attributes of an element that stays are its new ones, keyed by its old
    // index path, so an element that leaves or enters the visible area has both endpoints.
    view->subviewManager_->visibleViews().enumerate([&](CollectionElementCategory category,
                                                        const std::string &kind,
                                                        const IndexPath &indexPath,
                                                        const auto &visibleView) {
        if (!visibleView->layoutAttributes() || visibleView->updateAnimationCount_ > 0) {
            return;
        }
        const auto newIndexPath = category == CollectionElementCategory::Cell
                                      ? update.finalIndexPathForInitialIndexPath(indexPath)
                                      : update.finalIndexPathForSupplementaryElementOfKind(kind, indexPath);
        if (!newIndexPath) {
            return;
        }
        auto initial = visibleView->layoutAttributes()->copy();
        initial->setIndexPath(*newIndexPath);
        initialAnimationAttributes_.emplace(ElementKey{category, kind, *newIndexPath}, initial);
    });
    for (const auto &element : newModel.layoutAttributesForElementsInRect(view->visibleBounds())) {
        const auto category = element->representedElementCategory();
        const auto &kind = element->representedElementKind();
        const auto oldIndexPath =
            category == CollectionElementCategory::Cell
                ? update.initialIndexPathForFinalIndexPath(element->indexPath())
                : update.initialIndexPathForSupplementaryElementOfKind(kind, element->indexPath());
        if (!oldIndexPath) {
            continue;
        }
        auto final = element->copy();
        final->setIndexPath(*oldIndexPath);
        finalAnimationAttributes_.emplace(ElementKey{category, kind, *oldIndexPath}, final);
    }
}

void CollectionViewLayout::finalizeCollectionViewUpdate() {
    initialAnimationAttributes_.clear();
    finalAnimationAttributes_.clear();
    insertedSupplementaryIndexPaths_.clear();
    deletedSupplementaryIndexPaths_.clear();
    insertedDecorationIndexPaths_.clear();
    deletedDecorationIndexPaths_.clear();
    finalizeCollectionViewUpdates();
    currentUpdate_ = nullptr;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::initialLayoutAttributesForAppearingItemAtIndexPath(const IndexPath &indexPath) {
    const auto found = initialAnimationAttributes_.find({CollectionElementCategory::Cell, {}, indexPath});
    if (found != initialAnimationAttributes_.end()) {
        return found->second->copy();
    }
    if (transitioningFromLayout_) {
        return transitioningFromLayout_->layoutAttributesForItemAtIndexPath(indexPath);
    }
    const auto view = collectionView();
    if (!view || !view->collectionViewData_->isIndexPathValid(indexPath)) {
        return nullptr;
    }
    const auto attributes = layoutAttributesForItemAtIndexPath(indexPath);
    if (!attributes) {
        return nullptr;
    }
    auto initial = attributes->copy();
    initial->setAlpha(0);
    return initial;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::finalLayoutAttributesForDisappearingItemAtIndexPath(const IndexPath &indexPath) {
    const auto found = finalAnimationAttributes_.find({CollectionElementCategory::Cell, {}, indexPath});
    if (found != finalAnimationAttributes_.end()) {
        return found->second->copy();
    }
    if (transitioningToLayout_) {
        return transitioningToLayout_->layoutAttributesForItemAtIndexPath(indexPath);
    }
    const auto view = collectionView();
    if (!view) {
        return nullptr;
    }
    const auto cell =
        view->subviewManager_->visibleViews().view(CollectionElementCategory::Cell, {}, indexPath);
    if (!cell || !cell->layoutAttributes()) {
        return nullptr;
    }
    auto final = cell->layoutAttributes()->copy();
    final->setAlpha(0);
    return final;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::initialLayoutAttributesForAppearingSupplementaryElementOfKind(
    const std::string &elementKind, const IndexPath &indexPath
) {
    const auto found = initialAnimationAttributes_.find(
        {CollectionElementCategory::SupplementaryView, elementKind, indexPath}
    );
    if (found != initialAnimationAttributes_.end()) {
        return found->second->copy();
    }
    if (transitioningFromLayout_) {
        return transitioningFromLayout_->layoutAttributesForSupplementaryViewOfKind(elementKind, indexPath);
    }
    const auto attributes = layoutAttributesForSupplementaryViewOfKind(elementKind, indexPath);
    if (!attributes) {
        return nullptr;
    }
    auto initial = attributes->copy();
    initial->setAlpha(0);
    return initial;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::finalLayoutAttributesForDisappearingSupplementaryElementOfKind(
    const std::string &elementKind, const IndexPath &indexPath
) {
    const auto found = finalAnimationAttributes_.find(
        {CollectionElementCategory::SupplementaryView, elementKind, indexPath}
    );
    if (found != finalAnimationAttributes_.end()) {
        return found->second->copy();
    }
    if (transitioningToLayout_) {
        return transitioningToLayout_->layoutAttributesForSupplementaryViewOfKind(elementKind, indexPath);
    }
    const auto view = collectionView();
    if (!view) {
        return nullptr;
    }
    const auto visible = view->subviewManager_->visibleViews().view(
        CollectionElementCategory::SupplementaryView, elementKind, indexPath
    );
    if (!visible || !visible->layoutAttributes()) {
        return nullptr;
    }
    auto final = visible->layoutAttributes()->copy();
    final->setAlpha(0);
    return final;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::initialLayoutAttributesForAppearingDecorationElementOfKind(
    const std::string &elementKind, const IndexPath &indexPath
) {
    const auto found =
        initialAnimationAttributes_.find({CollectionElementCategory::DecorationView, elementKind, indexPath});
    if (found != initialAnimationAttributes_.end()) {
        return found->second->copy();
    }
    if (transitioningFromLayout_) {
        return transitioningFromLayout_->layoutAttributesForDecorationViewOfKind(elementKind, indexPath);
    }
    const auto attributes = layoutAttributesForDecorationViewOfKind(elementKind, indexPath);
    if (!attributes) {
        return nullptr;
    }
    auto initial = attributes->copy();
    initial->setAlpha(0);
    return initial;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::finalLayoutAttributesForDisappearingDecorationElementOfKind(
    const std::string &elementKind, const IndexPath &indexPath
) {
    const auto found =
        finalAnimationAttributes_.find({CollectionElementCategory::DecorationView, elementKind, indexPath});
    if (found != finalAnimationAttributes_.end()) {
        return found->second->copy();
    }
    if (transitioningToLayout_) {
        return transitioningToLayout_->layoutAttributesForDecorationViewOfKind(elementKind, indexPath);
    }
    const auto view = collectionView();
    if (!view) {
        return nullptr;
    }
    const auto visible = view->subviewManager_->visibleViews().view(
        CollectionElementCategory::DecorationView, elementKind, indexPath
    );
    if (!visible || !visible->layoutAttributes()) {
        return nullptr;
    }
    auto final = visible->layoutAttributes()->copy();
    final->setAlpha(0);
    return final;
}

std::vector<IndexPath>
CollectionViewLayout::indexPathsToInsertForSupplementaryViewOfKind(const std::string &elementKind) {
    const auto found = insertedSupplementaryIndexPaths_.find(elementKind);
    return found == insertedSupplementaryIndexPaths_.end() ? std::vector<IndexPath>{} : found->second;
}

std::vector<IndexPath>
CollectionViewLayout::indexPathsToDeleteForSupplementaryViewOfKind(const std::string &elementKind) {
    const auto found = deletedSupplementaryIndexPaths_.find(elementKind);
    return found == deletedSupplementaryIndexPaths_.end() ? std::vector<IndexPath>{} : found->second;
}

std::vector<IndexPath>
CollectionViewLayout::indexPathsToInsertForDecorationViewOfKind(const std::string &elementKind) {
    const auto found = insertedDecorationIndexPaths_.find(elementKind);
    return found == insertedDecorationIndexPaths_.end() ? std::vector<IndexPath>{} : found->second;
}

std::vector<IndexPath>
CollectionViewLayout::indexPathsToDeleteForDecorationViewOfKind(const std::string &elementKind) {
    const auto found = deletedDecorationIndexPaths_.find(elementKind);
    return found == deletedDecorationIndexPaths_.end() ? std::vector<IndexPath>{} : found->second;
}

void CollectionViewLayout::prepareForTransitionToLayout(const std::shared_ptr<CollectionViewLayout> &) {}

void CollectionViewLayout::prepareForTransitionFromLayout(const std::shared_ptr<CollectionViewLayout> &) {}

void CollectionViewLayout::finalizeLayoutTransition() {}

std::optional<IndexPath>
CollectionViewLayout::targetIndexPathForInteractivelyMovingItem(const IndexPath &, ipr::Point position) {
    // The item under the position.
    const auto view = collectionView();
    return view ? view->indexPathForItemAtPoint(position) : std::nullopt;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewLayout::layoutAttributesForInteractivelyMovingItemAtIndexPath(
    const IndexPath &indexPath, ipr::Point targetPosition
) {
    // The moving item follows the position above every other item.
    const auto attributes = layoutAttributesForItemAtIndexPath(indexPath);
    if (!attributes) {
        return nullptr;
    }
    auto moving = attributes->copy();
    moving->setCenter(targetPosition);
    moving->setZIndex(std::numeric_limits<long>::max());
    return moving;
}

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewLayout::invalidationContextForInteractivelyMovingItems(
    const std::vector<IndexPath> &targetIndexPaths,
    ipr::Point targetPosition,
    const std::vector<IndexPath> &previousIndexPaths,
    ipr::Point
) {
    auto context = makeInvalidationContext();
    context->targetIndexPathsForMovingItems_ = targetIndexPaths;
    context->previousIndexPathsForMovingItems_ = previousIndexPaths;
    context->interactiveMovementTarget_ = targetPosition;
    return context;
}

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewLayout::invalidationContextForEndingInteractiveMovementOfItems(
    const std::vector<IndexPath> &finalIndexPaths, const std::vector<IndexPath> &previousIndexPaths, bool
) {
    auto context = makeInvalidationContext();
    context->targetIndexPathsForMovingItems_ = finalIndexPaths;
    context->previousIndexPathsForMovingItems_ = previousIndexPaths;
    context->intent_ = CollectionViewLayoutInvalidationIntent::EndInteractiveReordering;
    return context;
}

std::optional<IndexPath>
CollectionViewLayout::finalIndexPathForInitialIndexPath(const IndexPath &indexPath) const {
    return currentUpdate_ ? currentUpdate_->finalIndexPathForInitialIndexPath(indexPath)
                          : std::optional<IndexPath>(indexPath);
}

std::optional<IndexPath>
CollectionViewLayout::initialIndexPathForFinalIndexPath(const IndexPath &indexPath) const {
    return currentUpdate_ ? currentUpdate_->initialIndexPathForFinalIndexPath(indexPath)
                          : std::optional<IndexPath>(indexPath);
}

size_t CollectionViewLayout::numberOfSections() const {
    const auto view = collectionView();
    return view ? view->collectionViewData_->numberOfSections() : 0;
}

size_t CollectionViewLayout::numberOfItemsInSection(size_t section) const {
    const auto view = collectionView();
    return view ? view->collectionViewData_->numberOfItemsInSection(section) : 0;
}

bool CollectionViewLayout::itemHasBackgroundFill(const IndexPath &indexPath) const {
    const auto view = collectionView();
    if (!view) {
        return false;
    }
    if (const auto cell = view->cellForItemAtIndexPath(indexPath)) {
        return cell->backgroundFillIsCustomized();
    }
    return view->selectedIndexPaths_.count(indexPath) != 0 ||
           view->highlightedIndexPaths_.count(indexPath) != 0;
}

double CollectionViewLayout::displayScale() const {
    const auto view = collectionView();
    const double scale = view ? view->traitCollection().displayScale : 0;
    return scale > 0 ? scale : 1;
}

} // namespace uiui
