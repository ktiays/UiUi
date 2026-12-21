//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Views/CollectionView/Internal/CollectionViewData.h"
#include "UiUi/Views/CollectionView/CollectionViewUpdateItem.h"
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace uiui::detail::collectionView {

// Orders update items by the index path of their action: section first, then item, with a section-level
// item after the items of its section.
bool compareIndexPaths(const CollectionViewUpdateItem &a, const CollectionViewUpdateItem &b);

// CompareIndexPathsForMoves:: section moves first.
bool compareIndexPathsForMoves(const CollectionViewUpdateItem &a, const CollectionViewUpdateItem &b);

// The index path an update item acts on: the final one for inserts, the initial one otherwise.
IndexPath actionIndexPath(const CollectionViewUpdateItem &item);

// One batch update, UICollectionViewUpdate: the models before and after it, and the maps between their
// sections and global item indexes. Layouts, the selection and the view animations translate index paths
// through it.
class CollectionViewUpdate {
    public:
    // `updateItems` are the sorted deletes, moves and inserts, with reloads already converted.
    CollectionViewUpdate(
        std::vector<CollectionViewUpdateItem> updateItems,
        std::unique_ptr<CollectionViewData> oldModel,
        CollectionViewData &newModel
    );

    const std::vector<CollectionViewUpdateItem> &updateItems() const {
        return updateItems_;
    }

    CollectionViewData &oldModel() const {
        return *oldModel_;
    }

    CollectionViewData &newModel() const {
        return *newModel_;
    }

    // Empty when the maps are consistent.
    const std::string &invalidUpdatesErrorMessage() const {
        return error_;
    }

    bool updatesAreInvalid() const {
        return !error_.empty();
    }

    std::optional<size_t> finalSectionIndexForInitialSectionIndex(size_t section) const;

    std::optional<size_t> initialSectionIndexForFinalSectionIndex(size_t section) const;

    std::optional<size_t> finalGlobalIndexForInitialGlobalIndex(size_t index) const;

    std::optional<size_t> initialGlobalIndexForFinalGlobalIndex(size_t index) const;

    // Nullopt for deleted items (and items of deleted sections).
    std::optional<IndexPath> finalIndexPathForInitialIndexPath(const IndexPath &indexPath) const;

    // Nullopt for inserted items.
    std::optional<IndexPath> initialIndexPathForFinalIndexPath(const IndexPath &indexPath) const;

    bool hasMovedItemWithSourceIndexPath(const IndexPath &indexPath) const {
        return moveSources_.count(indexPath) != 0;
    }

    bool hasMovedItemWithDestinationIndexPath(const IndexPath &indexPath) const {
        return moveDestinations_.count(indexPath) != 0;
    }

    const std::set<size_t> &deletedSections() const {
        return deletedSections_;
    }

    const std::set<size_t> &insertedSections() const {
        return insertedSections_;
    }

    // MARK: Supplementary and decoration elements (_computeAuxiliaryUpdates)

    // Records the auxiliary elements the layout inserts and deletes; the layout calls it after
    // prepareForCollectionViewUpdates.
    void computeAuxiliaryUpdates(CollectionViewLayout &layout);

    bool hasDeletedAuxiliaryElementOfKind(const std::string &kind, const IndexPath &indexPath) const;

    bool hasInsertedAuxiliaryElementOfKind(const std::string &kind, const IndexPath &indexPath) const;

    std::optional<IndexPath>
    finalIndexPathForSupplementaryElementOfKind(const std::string &kind, const IndexPath &indexPath) const;

    std::optional<IndexPath>
    initialIndexPathForSupplementaryElementOfKind(const std::string &kind, const IndexPath &indexPath) const;

    ipr::Point oldContentOffset;
    ipr::Point newContentOffset;
    bool animated = false;

    private:
    void generateUpdateMaps();

    std::vector<CollectionViewUpdateItem> updateItems_;
    std::unique_ptr<CollectionViewData> oldModel_;
    CollectionViewData *newModel_ = nullptr;
    std::vector<std::optional<size_t>> oldToNewSection_;
    std::vector<std::optional<size_t>> newToOldSection_;
    std::vector<std::optional<size_t>> oldToNewItem_;
    std::vector<std::optional<size_t>> newToOldItem_;
    std::set<size_t> deletedSections_;
    std::set<size_t> insertedSections_;
    std::set<IndexPath> moveSources_;
    std::set<IndexPath> moveDestinations_;
    // Auxiliary elements by section and kind; top-level elements (item NotFound) use their
    // section as the index.
    std::map<std::string, std::set<IndexPath>> deletedAuxiliaries_;
    std::map<std::string, std::set<IndexPath>> insertedAuxiliaries_;
    bool auxiliaryUpdatesComputed_ = false;
    std::string error_;
};

} // namespace uiui::detail::collectionView
