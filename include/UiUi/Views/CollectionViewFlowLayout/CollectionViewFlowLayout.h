//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionView.h"
#include "UiUi/Views/View/EdgeInsets.h"
#include <limits>
#include <memory>
#include <optional>

namespace uiui {

namespace detail::flowLayout {
class FlowLayoutInfo;
class FlowLayoutSection;
} // namespace detail::flowLayout

// Where section insets are measured from, UICollectionViewFlowLayoutSectionInsetReference.
enum class CollectionViewFlowLayoutSectionInsetReference {
    FromContentInset,
    FromSafeArea,
    FromLayoutMargins
};

// estimatedItemSize value that sizes every item with its cell and estimates the unmeasured ones with
// the mean of the measured sizes, UICollectionViewFlowLayoutAutomaticSize.
inline constexpr ipr::Size CollectionViewFlowLayoutAutomaticSize{
    std::numeric_limits<double>::max(), std::numeric_limits<double>::max()
};

// UICollectionViewDelegateFlowLayout: per-item and per-section metrics. std::nullopt uses the layout's
// property. The layout asks sizeForItemAtIndexPath for the first item of a pass; when that returns
// std::nullopt it treats the method as unimplemented for the whole pass, as UIKit does for a
// delegate that does not respond to it.
class CollectionViewDelegateFlowLayout : public CollectionViewDelegate {
    public:
    virtual std::optional<ipr::Size>
    sizeForItemAtIndexPath(CollectionView &, CollectionViewLayout &, const IndexPath &) {
        return std::nullopt;
    }

    virtual std::optional<EdgeInsets>
    insetForSectionAtIndex(CollectionView &, CollectionViewLayout &, size_t) {
        return std::nullopt;
    }

    virtual std::optional<double>
    minimumLineSpacingForSectionAtIndex(CollectionView &, CollectionViewLayout &, size_t) {
        return std::nullopt;
    }

    virtual std::optional<double>
    minimumInteritemSpacingForSectionAtIndex(CollectionView &, CollectionViewLayout &, size_t) {
        return std::nullopt;
    }

    virtual std::optional<ipr::Size>
    referenceSizeForHeaderInSection(CollectionView &, CollectionViewLayout &, size_t) {
        return std::nullopt;
    }

    virtual std::optional<ipr::Size>
    referenceSizeForFooterInSection(CollectionView &, CollectionViewLayout &, size_t) {
        return std::nullopt;
    }
};

// UICollectionViewFlowLayoutInvalidationContext. Both flags default to true: a plain invalidation asks
// the delegate for its metrics again and recomputes every frame.
class CollectionViewFlowLayoutInvalidationContext : public CollectionViewLayoutInvalidationContext {
    public:
    bool invalidateFlowLayoutDelegateMetrics() const {
        return invalidateFlowLayoutDelegateMetrics_;
    }

    void setInvalidateFlowLayoutDelegateMetrics(bool invalidate) {
        invalidateFlowLayoutDelegateMetrics_ = invalidate;
    }

    bool invalidateFlowLayoutAttributes() const {
        return invalidateFlowLayoutAttributes_;
    }

    void setInvalidateFlowLayoutAttributes(bool invalidate) {
        invalidateFlowLayoutAttributes_ = invalidate;
    }

    private:
    bool invalidateFlowLayoutDelegateMetrics_ = true;
    bool invalidateFlowLayoutAttributes_ = true;
};

// Lays items out in lines that wrap across the scroll direction, with optional section headers and
// footers, UICollectionViewFlowLayout.
//
// Lines are justified edge to edge, and the last, incomplete line is left aligned; items are
// centered across each line. Headers and footers span the collection view across the scroll
// direction and sit above cells (zIndex 10). With estimatedItemSize set, cells size themselves with
// sizeThatFits (see CollectionView.md).
class CollectionViewFlowLayout : public CollectionViewLayout {
    public:
    CollectionViewFlowLayout();

    ~CollectionViewFlowLayout() override;

    CollectionViewScrollDirection scrollDirection() const {
        return scrollDirection_;
    }

    void setScrollDirection(CollectionViewScrollDirection direction);

    double minimumLineSpacing() const {
        return lineSpacing_;
    }

    void setMinimumLineSpacing(double spacing);

    double minimumInteritemSpacing() const {
        return interitemSpacing_;
    }

    void setMinimumInteritemSpacing(double spacing);

    ipr::Size itemSize() const {
        return itemSize_;
    }

    void setItemSize(ipr::Size size);

    ipr::Size estimatedItemSize() const {
        return estimatedItemSize_;
    }

    void setEstimatedItemSize(ipr::Size size);

    EdgeInsets sectionInset() const {
        return sectionInset_;
    }

    void setSectionInset(EdgeInsets inset);

    CollectionViewFlowLayoutSectionInsetReference sectionInsetReference() const {
        return sectionInsetReference_;
    }

    void setSectionInsetReference(CollectionViewFlowLayoutSectionInsetReference reference) {
        sectionInsetReference_ = reference;
    }

    // Only the extent along the scroll direction is used; headers and footers span the other axis.
    ipr::Size headerReferenceSize() const {
        return headerReferenceSize_;
    }

    void setHeaderReferenceSize(ipr::Size size);

    ipr::Size footerReferenceSize() const {
        return footerReferenceSize_;
    }

    void setFooterReferenceSize(ipr::Size size);

    bool sectionHeadersPinToVisibleBounds() const {
        return sectionHeadersPinToVisibleBounds_;
    }

    void setSectionHeadersPinToVisibleBounds(bool pins) {
        sectionHeadersPinToVisibleBounds_ = pins;
    }

    bool sectionFootersPinToVisibleBounds() const {
        return sectionFootersPinToVisibleBounds_;
    }

    void setSectionFootersPinToVisibleBounds(bool pins) {
        sectionFootersPinToVisibleBounds_ = pins;
    }

    // MARK: CollectionViewLayout

    std::shared_ptr<CollectionViewLayoutInvalidationContext> makeInvalidationContext() const override;

    void invalidateLayoutWithContext(
        const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context
    ) override;

    void prepareLayout() override;

    ipr::Size collectionViewContentSize() override;

    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>>
    layoutAttributesForElementsInRect(ipr::Rect rect) override;

    std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForItemAtIndexPath(const IndexPath &indexPath) override;

    std::shared_ptr<CollectionViewLayoutAttributes> layoutAttributesForSupplementaryViewOfKind(
        const std::string &elementKind, const IndexPath &indexPath
    ) override;

    bool shouldInvalidateLayoutForBoundsChange(ipr::Rect newBounds) override;

    std::shared_ptr<CollectionViewLayoutInvalidationContext>
    invalidationContextForBoundsChange(ipr::Rect newBounds) override;

    bool shouldInvalidateLayoutForPreferredLayoutAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
        const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
    ) override;

    std::shared_ptr<CollectionViewLayoutInvalidationContext> invalidationContextForPreferredLayoutAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
        const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
    ) override;

    CollectionViewLayoutAxis layoutAxis() const override;

    bool estimatesSizes() const override;

    bool constrainsWidthForSelfSizing(const CollectionViewLayoutAttributes &) const override {
        return false;
    }

    bool constrainsHeightForSelfSizing(const CollectionViewLayoutAttributes &) const override {
        return false;
    }

    private:
    // _fetchItemsInfoForRect:.
    void fetchItemsInfo();

    // _getSizingInfosWithExistingSizingDictionary:.
    void getSizingInfos();

    // _updateItemsLayoutForRect:allowsPartialUpdate:.
    void updateItemsLayout();

    double dimension() const;

    bool boundsAndInsetsAreValidForReferenceDimension() const;

    EdgeInsets adjustedSectionInset(EdgeInsets inset, bool horizontalAxis) const;

    ipr::Size effectiveEstimatedItemSize() const;

    std::optional<ipr::Rect> frameForItem(const IndexPath &indexPath) const;

    std::optional<ipr::Rect> frameForHeaderInSection(size_t section, ipr::Rect visible) const;

    std::optional<ipr::Rect> frameForFooterInSection(size_t section, ipr::Rect visible) const;

    ipr::Rect visibleRect() const;

    void invalidateAfterSetterChange();

    void resetCachedItems();

    CollectionViewScrollDirection scrollDirection_ = CollectionViewScrollDirection::Vertical;
    double interitemSpacing_ = 10;
    double lineSpacing_ = 10;
    ipr::Size itemSize_{50, 50};
    ipr::Size estimatedItemSize_;
    ipr::Size headerReferenceSize_;
    ipr::Size footerReferenceSize_;
    EdgeInsets sectionInset_;
    CollectionViewFlowLayoutSectionInsetReference sectionInsetReference_ =
        CollectionViewFlowLayoutSectionInsetReference::FromContentInset;
    bool sectionHeadersPinToVisibleBounds_ = false;
    bool sectionFootersPinToVisibleBounds_ = false;
    bool layoutComputed_ = false;
    bool metricsValid_ = false;
    std::unique_ptr<detail::flowLayout::FlowLayoutInfo> data_;
    ipr::Size currentLayoutSize_;
    std::map<IndexPath, std::shared_ptr<CollectionViewLayoutAttributes>> cachedItemAttributes_;
    // Sizes measured by self-sizing cells, kept across invalidations.
    std::map<IndexPath, ipr::Size> measuredSizes_;
    ipr::Size measuredSum_;
    size_t measuredCount_ = 0;
};

} // namespace uiui
