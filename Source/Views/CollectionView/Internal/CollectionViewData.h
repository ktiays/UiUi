//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionViewLayout.h"
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace uiui::detail::collectionView {

// The collection view's cache of data source counts and layout attributes, UICollectionViewData.
// Counts are fetched for every section at once, lazily. prepareLayout runs at most once per
// invalidation, from the first consumer. Attributes are requested from the layout for rects snapped
// to pages the size of the visible bounds, and cached until the next invalidation.
class CollectionViewData {
    public:
    CollectionViewData(CollectionView &collectionView, std::shared_ptr<CollectionViewLayout> layout);

    const std::shared_ptr<CollectionViewLayout> &layout() const {
        return layout_;
    }

    // MARK: Counts

    size_t numberOfSections();

    size_t numberOfItemsInSection(size_t section);

    size_t numberOfItems();

    size_t numberOfItemsBeforeSection(size_t section);

    bool isIndexPathValid(const IndexPath &indexPath);

    // The global item index of a valid index path, else nullopt.
    std::optional<size_t> globalIndexForItemAtIndexPath(const IndexPath &indexPath);

    std::optional<IndexPath> indexPathForItemAtGlobalIndex(size_t globalIndex);

    bool itemCountsAreValid() const {
        return itemCountsAreValid_;
    }

    // Whether the data source reports the cached counts (-[UICollectionViewData
    // dataSourceMatchesCurrentCounts]).
    bool dataSourceMatchesCurrentCounts();

    // MARK: Layout

    // Runs prepareLayout when the layout is invalid, then loads counts and the content size.
    void prepareToLoadData();

    void validateLayoutInRect(ipr::Rect rect);

    // Cells in global item order, then supplementary views, then decoration views. The cached
    // attribute objects are returned.
    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>>
    layoutAttributesForElementsInRect(ipr::Rect rect, bool cellsOnly = false);

    std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForItemAtIndexPath(const IndexPath &indexPath);

    std::shared_ptr<CollectionViewLayoutAttributes> layoutAttributesForGlobalItemIndex(size_t globalIndex);

    std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForSupplementaryElementOfKind(const std::string &kind, const IndexPath &indexPath);

    std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForDecorationViewOfKind(const std::string &kind, const IndexPath &indexPath);

    // The cached supplementary and decoration attributes, without asking the layout
    // (existingSupplementaryLayoutAttributes).
    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> existingAuxiliaryLayoutAttributes() const;

    // The supplementary and decoration element kinds seen in cached attributes.
    std::set<std::string> knownSupplementaryElementKinds() const;

    std::set<std::string> knownDecorationElementKinds() const;

    ipr::Rect collectionViewContentRect();

    ipr::Size contentSize() const {
        return contentSize_;
    }

    void setContentSize(ipr::Size size) {
        contentSize_ = size;
    }

    bool isLayoutPrepared() const {
        return layoutIsPrepared_;
    }

    // A locked model answers from its cache only; the old model of a batch update is locked.
    bool isLayoutLocked() const {
        return layoutLocked_;
    }

    void setLayoutLocked(bool locked) {
        layoutLocked_ = locked;
    }

    // MARK: Invalidation

    // Drops the layout cache, and the counts unless `keepItemCounts`.
    void invalidate(bool keepItemCounts);

    void invalidateItemsAtIndexPaths(const std::set<IndexPath> &indexPaths);

    void invalidateSupplementaryIndexPaths(const std::map<std::string, std::set<IndexPath>> &indexPaths);

    void invalidateDecorationIndexPaths(const std::map<std::string, std::set<IndexPath>> &indexPaths);

    private:
    void updateItemCounts();

    void validateContentSize();

    void validateAttributesMapInRect(ipr::Rect rect);

    void setLayoutAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &attributes, size_t globalIndex
    );

    std::vector<size_t> indexesOfItemsInRect(ipr::Rect rect) const;

    std::weak_ptr<CollectionView> collectionView_;
    CollectionView *collectionViewPointer_ = nullptr;
    std::shared_ptr<CollectionViewLayout> layout_;
    std::vector<size_t> sectionItemCounts_;
    std::vector<size_t> sectionStarts_;
    size_t totalItemCount_ = 0;
    std::unordered_map<size_t, std::shared_ptr<CollectionViewLayoutAttributes>> globalItemMap_;
    std::map<std::string, std::map<IndexPath, std::shared_ptr<CollectionViewLayoutAttributes>>>
        supplementaryAttributes_;
    std::map<std::string, std::map<IndexPath, std::shared_ptr<CollectionViewLayoutAttributes>>>
        decorationAttributes_;
    std::set<size_t> itemsAwaitingValidation_;
    std::map<std::string, std::set<IndexPath>> invalidatedSupplementaries_;
    std::map<std::string, std::set<IndexPath>> invalidatedDecorations_;
    // The rect the cache covers and the frames of the cached cells. UIKit indexes the frames with an
    // R-tree; a linear scan answers the same queries.
    std::optional<ipr::Rect> validLayoutRect_;
    std::vector<std::pair<ipr::Rect, size_t>> cellFrames_;
    ipr::Size contentSize_;
    bool contentSizeIsValid_ = false;
    bool itemCountsAreValid_ = false;
    bool layoutIsPreparing_ = false;
    bool layoutIsPrepared_ = false;
    bool layoutLocked_ = false;
};

} // namespace uiui::detail::collectionView
