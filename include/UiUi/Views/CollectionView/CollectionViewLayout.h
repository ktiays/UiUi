//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Colors/Color.h"

#include "UiUi/Views/CollectionView/CollectionViewLayoutAttributes.h"
#include "UiUi/Views/CollectionView/CollectionViewUpdateItem.h"
#include "UiUi/Views/View/View.h"
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace uiui {

class CollectionView;
class CollectionReusableView;

namespace detail::collectionView {
class CollectionViewData;
class CollectionViewUpdate;
} // namespace detail::collectionView

namespace detail {
class OrthogonalScrollerSectionController;

// How the collection view hosts a section that scrolls across the layout's scroll direction: the nested
// scroll view's frame and content, in collection view content coordinates, and its scrolling behavior.
struct OrthogonalSectionDescriptor {
    size_t section = 0;
    // The axis the section scrolls along.
    bool horizontal = true;
    ipr::Rect scrollViewFrame;
    ipr::Rect contentFrame;
    double decelerationRate = 0.998;
    bool bounces = true;
    bool alwaysBounce = false;
    // Paging behaviors page by pagingDimension (one group plus its spacing), or by the scroll view's
    // size when it is zero.
    bool pagingEnabled = false;
    double pagingDimension = 0;
    // Extra inset on both scroll-axis edges that centers groups (groupPagingCentered).
    double centeringInset = 0;
    // The scroll position relative to the resting position.
    ipr::Point contentOffset;
};
} // namespace detail

enum class CollectionViewLayoutInvalidationIntent {
    Unspecified,
    OriginChange,
    SizeChange,
    ReloadData,
    DynamicAnimator,
    PreferredAttributes,
    OrthogonalScrolling,
    InsetsChanges,
    Update,
    SwipeActions,
    PreferredSizingData,
    EndInteractiveReordering,
    RefreshVisibleElementAttributes,
    ScrollViewAdjustments,
    TraitsOrObservationChanges,
    DeferredWork,
    // A cell's background fill changed for a highlight or selection (_intent 10 of
    // _invalidationContextForCellBackgroundOrBottomSeparatorChangeAtIndexPath:...): only the
    // attributes of the named elements change.
    CellBackgroundChange,
};

// Describes which parts of a layout need to be recomputed, UICollectionViewLayoutInvalidationContext.
// Layouts subclass it to carry their own flags and return the subclass from makeInvalidationContext().
class CollectionViewLayoutInvalidationContext {
    public:
    virtual ~CollectionViewLayoutInvalidationContext() = default;

    // Set by the collection view when it reloads data or changes layouts. Neither implies the other.
    bool invalidateEverything() const {
        return invalidateEverything_;
    }

    bool invalidateDataSourceCounts() const {
        return invalidateDataSourceCounts_;
    }

    void invalidateItemsAtIndexPaths(const std::vector<IndexPath> &indexPaths);

    void invalidateSupplementaryElementsOfKind(
        const std::string &elementKind, const std::vector<IndexPath> &indexPaths
    );

    void invalidateDecorationElementsOfKind(
        const std::string &elementKind, const std::vector<IndexPath> &indexPaths
    );

    const std::set<IndexPath> &invalidatedItemIndexPaths() const {
        return invalidatedItems_;
    }

    const std::map<std::string, std::set<IndexPath>> &invalidatedSupplementaryIndexPaths() const {
        return invalidatedSupplementaries_;
    }

    const std::map<std::string, std::set<IndexPath>> &invalidatedDecorationIndexPaths() const {
        return invalidatedDecorations_;
    }

    // Added to the collection view's content offset and content size after the invalidation.
    ipr::Point contentOffsetAdjustment() const {
        return contentOffsetAdjustment_;
    }

    void setContentOffsetAdjustment(ipr::Point adjustment) {
        contentOffsetAdjustment_ = adjustment;
    }

    ipr::Size contentSizeAdjustment() const {
        return contentSizeAdjustment_;
    }

    void setContentSizeAdjustment(ipr::Size adjustment) {
        contentSizeAdjustment_ = adjustment;
    }

    // The update items of the batch update that caused the invalidation.
    const std::vector<CollectionViewUpdateItem> &updateItems() const {
        return updateItems_;
    }

    // Interactive movement state (UICollectionView's legacy reordering).
    const std::vector<IndexPath> &previousIndexPathsForInteractivelyMovingItems() const {
        return previousIndexPathsForMovingItems_;
    }

    const std::vector<IndexPath> &targetIndexPathsForInteractivelyMovingItems() const {
        return targetIndexPathsForMovingItems_;
    }

    ipr::Point interactiveMovementTarget() const {
        return interactiveMovementTarget_;
    }

    CollectionViewLayoutInvalidationIntent intent() const {
        return intent_;
    }

    // Whether the invalidation discards every cached attribute.
    bool requiresFullCacheInvalidation() const;

    private:
    friend class CollectionView;
    friend class CollectionViewLayout;
    friend class CollectionViewFlowLayout;
    friend class CollectionViewCompositionalLayout;
    friend class detail::collectionView::CollectionViewData;

    bool hasSpecificInvalidations() const {
        return !invalidatedItems_.empty() || !invalidatedSupplementaries_.empty() ||
               !invalidatedDecorations_.empty();
    }

    std::set<IndexPath> invalidatedItems_;
    std::map<std::string, std::set<IndexPath>> invalidatedSupplementaries_;
    std::map<std::string, std::set<IndexPath>> invalidatedDecorations_;
    std::vector<CollectionViewUpdateItem> updateItems_;
    std::vector<IndexPath> previousIndexPathsForMovingItems_;
    std::vector<IndexPath> targetIndexPathsForMovingItems_;
    ipr::Point interactiveMovementTarget_;
    ipr::Point contentOffsetAdjustment_;
    ipr::Size contentSizeAdjustment_;
    CollectionViewLayoutInvalidationIntent intent_ = CollectionViewLayoutInvalidationIntent::Unspecified;
    bool invalidateEverything_ = false;
    bool invalidateDataSourceCounts_ = false;
    bool retainExistingSizingInfoForEstimates_ = false;
};

// UICollectionViewScrollDirection, used by the flow and compositional layouts.
enum class CollectionViewScrollDirection { Vertical, Horizontal };

// The axis a layout scrolls along (UIKit's private _layoutAxis): the axis whose content offset
// restoration, scroll targets and target content offset clamping apply.
enum class CollectionViewLayoutAxis { None, Horizontal, Vertical };

// Computes the layout attributes of a collection view's elements, UICollectionViewLayout. The
// collection view owns its layout; a layout belongs to at most one collection view at a time.
//
// Subclasses compute their geometry in prepareLayout and answer the attribute queries from it. The
// base class answers every query with no attributes and never invalidates for bounds changes.
class CollectionViewLayout : public std::enable_shared_from_this<CollectionViewLayout> {
    public:
    using DecorationViewFactory = std::function<std::shared_ptr<CollectionReusableView>()>;

    CollectionViewLayout();

    virtual ~CollectionViewLayout();

    CollectionViewLayout(const CollectionViewLayout &) = delete;

    CollectionViewLayout &operator=(const CollectionViewLayout &) = delete;

    std::shared_ptr<CollectionView> collectionView() const {
        return collectionView_.lock();
    }

    // MARK: Invalidation

    // Invalidates with a new context from makeInvalidationContext(), or with the context the
    // collection view is invalidating with.
    void invalidateLayout();

    // Subclasses override to discard the state the context names, then call this implementation,
    // which forwards the context to the collection view.
    virtual void
    invalidateLayoutWithContext(const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context);

    // +invalidationContextClass: the context type invalidateLayout() creates.
    virtual std::shared_ptr<CollectionViewLayoutInvalidationContext> makeInvalidationContext() const;

    // MARK: Decoration views

    void registerDecorationView(const std::string &elementKind, DecorationViewFactory factory);

    template <class Decoration> void registerDecorationViewClass(const std::string &elementKind) {
        registerDecorationView(elementKind, [] { return std::make_shared<Decoration>(); });
    }

    // The collection view's background when it has none of its own; list layouts give their
    // list's color.
    virtual std::optional<Color> defaultBackgroundColor() const;

    // MARK: Providing layout attributes

    virtual void prepareLayout();

    virtual ipr::Size collectionViewContentSize();

    virtual std::vector<std::shared_ptr<CollectionViewLayoutAttributes>>
    layoutAttributesForElementsInRect(ipr::Rect rect);

    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForItemAtIndexPath(const IndexPath &indexPath);

    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForSupplementaryViewOfKind(const std::string &elementKind, const IndexPath &indexPath);

    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForDecorationViewOfKind(const std::string &elementKind, const IndexPath &indexPath);

    virtual ipr::Point
    targetContentOffsetForProposedContentOffset(ipr::Point proposedContentOffset, ipr::Point velocity);

    // Used after updates and layout changes. Clamps the offset along layoutAxis to the collection view's
    // valid range.
    virtual ipr::Point targetContentOffsetForProposedContentOffset(ipr::Point proposedContentOffset);

    // MARK: Responding to changes

    virtual bool shouldInvalidateLayoutForBoundsChange(ipr::Rect newBounds);

    virtual std::shared_ptr<CollectionViewLayoutInvalidationContext>
    invalidationContextForBoundsChange(ipr::Rect newBounds);

    virtual bool shouldInvalidateLayoutForPreferredLayoutAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
        const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
    );

    virtual std::shared_ptr<CollectionViewLayoutInvalidationContext>
    invalidationContextForPreferredLayoutAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
        const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
    );

    virtual void prepareForAnimatedBoundsChange(ipr::Rect oldBounds);

    virtual void finalizeAnimatedBoundsChange();

    // MARK: Updates

    virtual void prepareForCollectionViewUpdates(const std::vector<CollectionViewUpdateItem> &updateItems);

    virtual void finalizeCollectionViewUpdates();

    // Defaults: an inserted element fades in at its final attributes and a deleted element fades out
    // at the attributes it is displayed with.
    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    initialLayoutAttributesForAppearingItemAtIndexPath(const IndexPath &indexPath);

    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    finalLayoutAttributesForDisappearingItemAtIndexPath(const IndexPath &indexPath);

    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    initialLayoutAttributesForAppearingSupplementaryElementOfKind(
        const std::string &elementKind, const IndexPath &indexPath
    );

    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    finalLayoutAttributesForDisappearingSupplementaryElementOfKind(
        const std::string &elementKind, const IndexPath &indexPath
    );

    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    initialLayoutAttributesForAppearingDecorationElementOfKind(
        const std::string &elementKind, const IndexPath &indexPath
    );

    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    finalLayoutAttributesForDisappearingDecorationElementOfKind(
        const std::string &elementKind, const IndexPath &indexPath
    );

    // The supplementary and decoration elements of inserted and deleted sections by default.
    virtual std::vector<IndexPath>
    indexPathsToInsertForSupplementaryViewOfKind(const std::string &elementKind);

    virtual std::vector<IndexPath>
    indexPathsToDeleteForSupplementaryViewOfKind(const std::string &elementKind);

    virtual std::vector<IndexPath> indexPathsToInsertForDecorationViewOfKind(const std::string &elementKind);

    virtual std::vector<IndexPath> indexPathsToDeleteForDecorationViewOfKind(const std::string &elementKind);

    // MARK: Layout transitions

    virtual void prepareForTransitionToLayout(const std::shared_ptr<CollectionViewLayout> &newLayout);

    virtual void prepareForTransitionFromLayout(const std::shared_ptr<CollectionViewLayout> &oldLayout);

    virtual void finalizeLayoutTransition();

    // MARK: Interactive movement

    virtual std::optional<IndexPath>
    targetIndexPathForInteractivelyMovingItem(const IndexPath &previousIndexPath, ipr::Point position);

    virtual std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForInteractivelyMovingItemAtIndexPath(
        const IndexPath &indexPath, ipr::Point targetPosition
    );

    virtual std::shared_ptr<CollectionViewLayoutInvalidationContext>
    invalidationContextForInteractivelyMovingItems(
        const std::vector<IndexPath> &targetIndexPaths,
        ipr::Point targetPosition,
        const std::vector<IndexPath> &previousIndexPaths,
        ipr::Point previousPosition
    );

    virtual std::shared_ptr<CollectionViewLayoutInvalidationContext>
    invalidationContextForEndingInteractiveMovementOfItems(
        const std::vector<IndexPath> &finalIndexPaths,
        const std::vector<IndexPath> &previousIndexPaths,
        bool movementCancelled
    );

    // MARK: Layout direction

    // The direction the layout's geometry is written for. A UiUi application has no bundle development
    // region; UIKit falls back to "en" for one it cannot read, so the base class returns left to right.
    virtual UserInterfaceLayoutDirection developmentLayoutDirection() const;

    // Whether the collection view mirrors this layout horizontally when its effective direction is not
    // developmentLayoutDirection. NO in UIKit.
    virtual bool flipsHorizontallyInOppositeLayoutDirection() const;

    // Whether the collection view mirrors the layout's geometry for a view whose effective direction is
    // not the development direction. UICollectionViewLayoutCommonInit seeds it from
    // flipsHorizontallyInOppositeLayoutDirection; a C++ base constructor cannot call the subclass's
    // override, so the seed is taken at the first read or write instead.
    bool wantsRightToLeftHorizontalMirroringIfNeeded() const;

    void setWantsRightToLeftHorizontalMirroringIfNeeded(bool wants);

    // MARK: Layout properties used by the collection view

    virtual CollectionViewLayoutAxis layoutAxis() const {
        return CollectionViewLayoutAxis::None;
    }

    // Whether cells size themselves (_estimatesSizes). The collection view then asks visible cells
    // for their preferred attributes.
    virtual bool estimatesSizes() const {
        return false;
    }

    // Whether a reusable view fits the axis when it sizes itself (_shouldConstrainWidth/Height on
    // the view, set from the layout's attributes).
    virtual bool constrainsWidthForSelfSizing(const CollectionViewLayoutAttributes &) const {
        return true;
    }

    virtual bool constrainsHeightForSelfSizing(const CollectionViewLayoutAttributes &) const {
        return true;
    }

    // Whether supplementary elements of the kind are indexed like the items they are attached to, so
    // batch updates map them as items (_anchorForAuxiliaryElementOfKind: returning the item anchor).
    virtual bool supplementaryElementKindFollowsItems(const std::string &) const {
        return false;
    }

    protected:
    virtual void setCollectionView(const std::shared_ptr<CollectionView> &collectionView);

    // Invalidates through invalidateLayout so subclass overrides of it see the given context.
    void
    invalidateLayoutUsingContext(const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context);

    // The layout-level translator of the running batch update, which maps index paths between the
    // two sides of the update.
    std::optional<IndexPath> finalIndexPathForInitialIndexPath(const IndexPath &indexPath) const;

    std::optional<IndexPath> initialIndexPathForFinalIndexPath(const IndexPath &indexPath) const;

    // The screen scale layouts round geometry to: the collection view's trait display scale, or 1.
    double displayScale() const;

    // Whether the item is highlighted or selected and shows a fill for it: its cell's fill differs from
    // its normal fill; an item without a displayed cell counts when it is highlighted or selected.
    bool itemHasBackgroundFill(const IndexPath &indexPath) const;

    // The collection view's section and item counts as its model caches them, without reloading.
    size_t numberOfSections() const;

    size_t numberOfItemsInSection(size_t section) const;

    // The layout's attributes for elements the collection view needs during layout transitions.
    const std::shared_ptr<CollectionViewLayout> &transitioningFromLayout() const {
        return transitioningFromLayout_;
    }

    const std::shared_ptr<CollectionViewLayout> &transitioningToLayout() const {
        return transitioningToLayout_;
    }

    private:
    friend class CollectionView;
    friend class detail::collectionView::CollectionViewData;
    friend class detail::OrthogonalScrollerSectionController;

    // MARK: Orthogonal scrolling sections (compositional layout)

    // Whether some section scrolls across the scroll direction; the collection view then asks the
    // layout for every rect instead of its cache
    // (_extendedAttributesQueryIncludingOrthogonalScrollingRegions).
    virtual bool hasOrthogonalScrollingSections() const {
        return false;
    }

    virtual std::vector<detail::OrthogonalSectionDescriptor> orthogonalSectionDescriptors() const {
        return {};
    }

    // The scroll position of an orthogonal section relative to its resting position.
    virtual std::optional<ipr::Point> orthogonalScrollOffsetForSection(size_t) const {
        return std::nullopt;
    }

    virtual void setOrthogonalScrollOffset(size_t, ipr::Point) {}

    // Where a drag in an orthogonal section comes to rest for its scrolling behavior.
    virtual ipr::Point targetOrthogonalScrollOffset(size_t, ipr::Point proposed, ipr::Point) {
        return proposed;
    }

    // The item's highlighted or selected fill appeared or went away.
    virtual void cellBackgroundChangedAtIndexPath(const IndexPath &) {}

    // The collection view's layout adjustments (its navigation controller's collapsed top spacing)
    // changed; a layout ignores it.
    virtual void scrollViewLayoutAdjustmentsChanged() {}

    struct ElementKey {
        CollectionElementCategory category = CollectionElementCategory::Cell;
        std::string kind;
        IndexPath indexPath;

        auto operator<=>(const ElementKey &) const = default;
    };

    // Records the endpoints of the displayed elements, then calls prepareForCollectionViewUpdates.
    void prepareForCollectionViewUpdates(
        const std::vector<CollectionViewUpdateItem> &updateItems,
        const detail::collectionView::CollectionViewUpdate &update,
        bool animated
    );

    void finalizeCollectionViewUpdate();

    std::shared_ptr<CollectionReusableView> makeDecorationView(const std::string &elementKind) const;

    std::weak_ptr<CollectionView> collectionView_;
    mutable std::optional<bool> wantsRightToLeftHorizontalMirroringIfNeeded_;
    std::shared_ptr<CollectionViewLayoutInvalidationContext> invalidationContext_;
    std::map<ElementKey, std::shared_ptr<CollectionViewLayoutAttributes>> initialAnimationAttributes_;
    std::map<ElementKey, std::shared_ptr<CollectionViewLayoutAttributes>> finalAnimationAttributes_;
    std::map<std::string, std::vector<IndexPath>> insertedSupplementaryIndexPaths_;
    std::map<std::string, std::vector<IndexPath>> deletedSupplementaryIndexPaths_;
    std::map<std::string, std::vector<IndexPath>> insertedDecorationIndexPaths_;
    std::map<std::string, std::vector<IndexPath>> deletedDecorationIndexPaths_;
    std::unordered_map<std::string, DecorationViewFactory> decorationViewFactories_;
    const detail::collectionView::CollectionViewUpdate *currentUpdate_ = nullptr;
    std::shared_ptr<CollectionViewLayout> transitioningFromLayout_;
    std::shared_ptr<CollectionViewLayout> transitioningToLayout_;
};

} // namespace uiui
