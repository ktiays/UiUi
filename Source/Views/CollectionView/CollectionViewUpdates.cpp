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
#include <map>
#include <stdexcept>
#include <string>

namespace uiui {

using namespace detail::collectionView;
using namespace detail::collectionView::geometry;

namespace {

std::string describe(const IndexPath &indexPath) {
    return "IndexPath{" + std::to_string(indexPath.section) + " - " + std::to_string(indexPath.item) + "}";
}

CollectionViewUpdateItem makeUpdateItem(CollectionUpdateAction action, const IndexPath &indexPath) {
    switch (action) {
        case CollectionUpdateAction::Insert:
            return {std::nullopt, indexPath, action};
        case CollectionUpdateAction::Delete:
            return {indexPath, std::nullopt, action};
        default:
            return {indexPath, indexPath, action};
    }
}

bool inverseCompareIndexPaths(const CollectionViewUpdateItem &a, const CollectionViewUpdateItem &b) {
    return compareIndexPaths(b, a);
}

IndexPath sectionPath(size_t section) {
    return {section, IndexPath::NotFound};
}

} // namespace

// MARK: - Entry points

void CollectionView::performBatchUpdates(const std::function<void()> &updates, UpdateCompletion completion) {
    const auto lifetime = shared_from_this();
    auto previous = std::move(updateCompletionHandler_);
    updateCompletionHandler_ = [previous = std::move(previous),
                                completion = std::move(completion)](bool finished) {
        if (previous) {
            previous(finished);
        }
        if (completion) {
            completion(finished);
        }
    };
    if (!isConnectedToDiffableDataSource()) {
        // The forced layout brings the displayed views up to date with the state before the update.
        layoutIfNeeded();
    }
    beginUpdates();
    try {
        if (updates) {
            updates();
        }
    } catch (...) {
        --updateCount_;
        if (updateCount_ == 0) {
            resetUpdateItemArrays();
            updating_ = false;
            updateCompletionHandler_ = {};
            resumeReloads();
        }
        throw;
    }
    endUpdates();
}

void CollectionView::beginUpdates() {
    if (updateCount_ == 0) {
        setupCellAnimations();
    }
    ++updateCount_;
}

void CollectionView::endUpdates() {
    if (updateCount_ == 0) {
        return;
    }
    if (--updateCount_ == 0) {
        endItemAnimations();
    }
}

bool CollectionView::hasUncommittedUpdates() const {
    return updateCount_ > 0;
}

void CollectionView::setupCellAnimations() {
    // Brings the displayed views in line with the model before the update and freezes reloads until the
    // update ends.
    attachLayoutIfNeeded();
    updateVisibleCellsNow(false);
    collectionViewData_->prepareToLoadData();
    updating_ = true;
    suspendReloads();
}

void CollectionView::resetUpdateItemArrays() {
    insertItems_.clear();
    deleteItems_.clear();
    reloadItems_.clear();
    moveItems_.clear();
}

void CollectionView::updateRowsAtIndexPaths(
    CollectionUpdateAction action, const std::vector<IndexPath> &indexPaths
) {
    if (ignoreBatchUpdatesAndFallBackToReloadData_) {
        return;
    }
    if (isConnectedToDiffableDataSource() && !performingInternalBatchUpdates_) {
        throw std::logic_error(
            "CollectionView must be updated via the CollectionViewDiffableDataSource APIs when acting as "
            "the CollectionView's dataSource: please do not call mutation APIs directly on CollectionView."
        );
    }
    const auto lifetime = shared_from_this();
    auto &items = action == CollectionUpdateAction::Insert   ? insertItems_
                  : action == CollectionUpdateAction::Delete ? deleteItems_
                                                             : reloadItems_;
    for (const auto &indexPath : indexPaths) {
        items.push_back(makeUpdateItem(action, indexPath));
    }
    reloadDataIfNeeded();
    if (!updating_) {
        setupCellAnimations();
        endItemAnimations();
    }
}

void CollectionView::updateSections(CollectionUpdateAction action, const std::vector<size_t> &sections) {
    if (ignoreBatchUpdatesAndFallBackToReloadData_) {
        return;
    }
    if (isConnectedToDiffableDataSource() && !performingInternalBatchUpdates_) {
        throw std::logic_error(
            "CollectionView must be updated via the CollectionViewDiffableDataSource APIs when acting as "
            "the CollectionView's dataSource: please do not call mutation APIs directly on CollectionView."
        );
    }
    const auto lifetime = shared_from_this();
    reloadDataIfNeeded();
    const bool implicit = !updating_;
    if (implicit) {
        setupCellAnimations();
    }
    auto &items = action == CollectionUpdateAction::Insert   ? insertItems_
                  : action == CollectionUpdateAction::Delete ? deleteItems_
                                                             : reloadItems_;
    for (const auto section : sections) {
        items.push_back(makeUpdateItem(action, sectionPath(section)));
    }
    if (implicit) {
        endItemAnimations();
    }
}

void CollectionView::insertItemsAtIndexPaths(const std::vector<IndexPath> &indexPaths) {
    updateRowsAtIndexPaths(CollectionUpdateAction::Insert, indexPaths);
}

void CollectionView::deleteItemsAtIndexPaths(const std::vector<IndexPath> &indexPaths) {
    updateRowsAtIndexPaths(CollectionUpdateAction::Delete, indexPaths);
}

void CollectionView::reloadItemsAtIndexPaths(const std::vector<IndexPath> &indexPaths) {
    updateRowsAtIndexPaths(CollectionUpdateAction::Reload, indexPaths);
}

void CollectionView::insertSections(const std::vector<size_t> &sections) {
    updateSections(CollectionUpdateAction::Insert, sections);
}

void CollectionView::deleteSections(const std::vector<size_t> &sections) {
    updateSections(CollectionUpdateAction::Delete, sections);
}

void CollectionView::reloadSections(const std::vector<size_t> &sections) {
    updateSections(CollectionUpdateAction::Reload, sections);
}

void CollectionView::moveItemAtIndexPath(const IndexPath &indexPath, const IndexPath &newIndexPath) {
    if (ignoreBatchUpdatesAndFallBackToReloadData_) {
        return;
    }
    if (isConnectedToDiffableDataSource() && !performingInternalBatchUpdates_) {
        throw std::logic_error(
            "CollectionView must be updated via the CollectionViewDiffableDataSource APIs when acting as "
            "the CollectionView's dataSource: please do not call mutation APIs directly on CollectionView."
        );
    }
    const auto lifetime = shared_from_this();
    moveItems_.emplace_back(indexPath, newIndexPath, CollectionUpdateAction::Move);
    reloadDataIfNeeded();
    if (!updating_) {
        setupCellAnimations();
        endItemAnimations();
    }
}

void CollectionView::moveSection(size_t section, size_t newSection) {
    if (ignoreBatchUpdatesAndFallBackToReloadData_) {
        return;
    }
    if (isConnectedToDiffableDataSource() && !performingInternalBatchUpdates_) {
        throw std::logic_error(
            "CollectionView must be updated via the CollectionViewDiffableDataSource APIs when acting as "
            "the CollectionView's dataSource: please do not call mutation APIs directly on CollectionView."
        );
    }
    const auto lifetime = shared_from_this();
    reloadDataIfNeeded();
    const bool implicit = !updating_;
    if (implicit) {
        setupCellAnimations();
    }
    moveItems_.emplace_back(sectionPath(section), sectionPath(newSection), CollectionUpdateAction::Move);
    if (implicit) {
        endItemAnimations();
    }
}

void CollectionView::reconfigureItemsAtIndexPaths(const std::vector<IndexPath> &indexPaths) {
    // The data source configures the existing cells again; an empty update animates any resulting layout
    // change.
    if (isConnectedToDiffableDataSource() && !performingInternalBatchUpdates_) {
        throw std::logic_error(
            "CollectionView must be updated via the CollectionViewDiffableDataSource APIs when acting as "
            "the CollectionView's dataSource: please do not call mutation APIs directly on CollectionView."
        );
    }
    const auto lifetime = shared_from_this();
    reloadDataIfNeeded();
    const bool implicit = !updating_;
    if (implicit) {
        setupCellAnimations();
    }
    const auto work = [&] {
        for (const auto &indexPath : indexPaths) {
            reconfigureItem(indexPath);
        }
    };
    if (!detail::ViewAnimationState::areAnimationsEnabled()) {
        work();
    } else {
        View::animateSpring(0.3, 0, 0, 0, {}, work);
    }
    if (implicit) {
        endItemAnimations();
    }
}

void CollectionView::reconfigureItem(const IndexPath &indexPath) {
    const auto cached = prefetch_->cacheItems.find(indexPath);
    if (cached != prefetch_->cacheItems.end()) {
        cached->second.needsReconfigure = true;
        return;
    }
    const auto view = subviewManager_->visibleViews().view(CollectionElementCategory::Cell, {}, indexPath);
    if (view) {
        reconfigureCell(std::static_pointer_cast<CollectionViewCell>(view), indexPath);
    }
}

void CollectionView::reconfigureCell(
    const std::shared_ptr<CollectionViewCell> &cell, const IndexPath &indexPath
) {
    if (cellBeingReconfigured_) {
        throw std::logic_error(
            "Attempted to reconfigure a cell while already in the process of reconfiguring a cell."
        );
    }
    const auto source = dataSource();
    if (!source) {
        return;
    }
    cellBeingReconfigured_ = cell;
    indexPathBeingReconfigured_ = indexPath;
    std::shared_ptr<CollectionViewCell> returned;
    try {
        returned = source->cellForItemAtIndexPath(*this, indexPath);
    } catch (...) {
        cellBeingReconfigured_.reset();
        indexPathBeingReconfigured_.reset();
        throw;
    }
    cellBeingReconfigured_.reset();
    indexPathBeingReconfigured_.reset();
    if (returned != cell) {
        throw std::logic_error(
            "CollectionView dataSource returned a different cell from cellForItemAtIndexPath than "
            "the cell being reconfigured, which is not allowed. When reconfiguring an item, you must obtain "
            "the existing cell by dequeuing a cell for the index path specified, using the same registration "
            "or reuse identifier that was used to dequeue the cell originally, and return the same cell. "
            "Index path: " +
            describe(indexPath)
        );
    }
}

// MARK: - Committing

void CollectionView::fallBackToReloadData() {
    // The completion runs asynchronously with finished = true.
    currentUpdate_.reset();
    auto completion = std::move(updateCompletionHandler_);
    updateCompletionHandler_ = {};
    reloadData();
    if (completion) {
        performAfterCurrentUpdate([completion = std::move(completion)] { completion(true); });
    }
}

void CollectionView::endItemAnimations() {
    const auto lifetime = shared_from_this();
    ++updateCount_;
    const auto finish = [&] {
        --updateCount_;
        resetUpdateItemArrays();
        updating_ = false;
        resumeReloads();
    };
    resetPrefetchState();
    if ((isConnectedToDiffableDataSource() && needsReload_) || ignoreBatchUpdatesAndFallBackToReloadData_) {
        ignoreBatchUpdatesAndFallBackToReloadData_ = false;
        resetUpdateItemArrays();
        fallBackToReloadData();
        finish();
        return;
    }

    // The old model is frozen; a fresh model asks the data source for the new counts when first needed.
    auto oldData = std::move(collectionViewData_);
    oldData->validateLayoutInRect(visibleBounds());
    oldData->setLayoutLocked(true);
    invalidatedItemIndexPaths_.clear();
    invalidatedSupplementaryIndexPaths_.clear();
    invalidatedDecorationIndexPaths_.clear();
    collectionViewData_ = std::make_unique<CollectionViewData>(*this, layout_);
    auto &newData = *collectionViewData_;

    std::stable_sort(deleteItems_.begin(), deleteItems_.end(), inverseCompareIndexPaths);
    std::stable_sort(insertItems_.begin(), insertItems_.end(), compareIndexPaths);
    std::vector<CollectionViewUpdateItem> reloads;
    for (const auto &item : reloadItems_) {
        const auto indexPath = actionIndexPath(item);
        if (std::none_of(reloads.begin(), reloads.end(), [&](const auto &other) {
                return actionIndexPath(other) == indexPath;
            })) {
            reloads.push_back(item);
        }
    }
    std::stable_sort(reloads.begin(), reloads.end(), compareIndexPaths);
    std::stable_sort(moveItems_.begin(), moveItems_.end(), compareIndexPathsForMoves);
    const auto originalDeletes = deleteItems_;
    const auto originalInserts = insertItems_;

    // Reloads expand into a delete and an insert; a reload of an item without a visible cell is dropped.
    std::set<size_t> deletedSectionOperations;
    std::set<size_t> insertedSectionOperations;
    for (const auto &item : deleteItems_) {
        if (item.isSectionOperation()) {
            deletedSectionOperations.insert(item.indexPathBeforeUpdate()->section);
        }
    }
    for (const auto &item : insertItems_) {
        if (item.isSectionOperation()) {
            insertedSectionOperations.insert(item.indexPathAfterUpdate()->section);
        }
    }
    for (const auto &reload : reloads) {
        const auto indexPath = *reload.indexPathBeforeUpdate();
        const bool itemLevel = !reload.isSectionOperation();
        if (itemLevel &&
            !subviewManager_->visibleViews().view(CollectionElementCategory::Cell, {}, indexPath)) {
            continue;
        }
        size_t newSection = indexPath.section;
        size_t newItem = indexPath.item;
        for (const auto &deletion : originalDeletes) {
            const auto deleted = *deletion.indexPathBeforeUpdate();
            if (deleted == indexPath) {
                finish();
                throw std::logic_error(
                    "attempt to delete and reload the same index path (" + describe(indexPath) + ")"
                );
            }
            size_t decrement = 0;
            if (deletion.isSectionOperation()) {
                if (deleted.section == indexPath.section) {
                    continue;
                }
                decrement = 1;
            }
            if (deleted.section <= newSection) {
                newSection -= decrement;
            }
            if (itemLevel && !deletion.isSectionOperation() && deleted.section == newSection &&
                !deletedSectionOperations.count(deleted.section)) {
                if (deleted.item <= newItem && newItem > 0) {
                    --newItem;
                }
                newSection = deleted.section;
            }
        }
        for (const auto &insertion : originalInserts) {
            const auto inserted = *insertion.indexPathAfterUpdate();
            const size_t increment = insertion.isSectionOperation() ? 1 : 0;
            if (inserted.section <= newSection) {
                newSection += increment;
            }
            if (itemLevel && !insertion.isSectionOperation() && inserted.section == newSection &&
                !insertedSectionOperations.count(inserted.section) && inserted.item <= newItem) {
                ++newItem;
            }
        }
        deleteItems_.push_back(makeUpdateItem(CollectionUpdateAction::Delete, indexPath));
        insertItems_.push_back(makeUpdateItem(
            CollectionUpdateAction::Insert,
            itemLevel ? IndexPath{newSection, newItem} : sectionPath(newSection)
        ));
    }
    std::stable_sort(deleteItems_.begin(), deleteItems_.end(), inverseCompareIndexPaths);
    std::stable_sort(insertItems_.begin(), insertItems_.end(), compareIndexPaths);

    // Explicit validation: deletes and move sources against the old model, inserts and move destinations
    // against the new one.
    const size_t oldSections = oldData->numberOfSections();
    const auto fail = [&](const std::string &message) {
        collectionViewData_ = std::move(oldData);
        collectionViewData_->setLayoutLocked(false);
        updateCompletionHandler_ = {};
        finish();
        throw std::logic_error(message);
    };
    std::set<size_t> deletedSections;
    std::vector<CollectionViewUpdateItem> deletes;
    for (const auto &item : deleteItems_) {
        const auto indexPath = *item.indexPathBeforeUpdate();
        for (const auto &move : moveItems_) {
            if (*move.indexPathBeforeUpdate() == indexPath) {
                fail(
                    item.isSectionOperation()
                        ? "attempt to perform a delete and a move from the same section (" +
                              std::to_string(indexPath.section) + ")"
                        : "attempt to perform a delete and a move from the same index path (" +
                              describe(indexPath) + ")"
                );
            }
        }
        if (item.isSectionOperation()) {
            if (indexPath.section >= oldSections) {
                fail(
                    "attempt to delete section " + std::to_string(indexPath.section) +
                    ", but there are only " + std::to_string(oldSections) + " sections before the update"
                );
            }
            deletedSections.insert(indexPath.section);
        }
    }
    for (const auto &item : deleteItems_) {
        const auto indexPath = *item.indexPathBeforeUpdate();
        if (item.isSectionOperation()) {
            deletes.push_back(item);
            continue;
        }
        if (indexPath.section >= oldSections) {
            fail(
                "attempt to delete item " + std::to_string(indexPath.item) + " from section " +
                std::to_string(indexPath.section) + ", but there are only " + std::to_string(oldSections) +
                " sections before the update"
            );
        }
        if (indexPath.item >= oldData->numberOfItemsInSection(indexPath.section)) {
            fail(
                "attempt to delete item " + std::to_string(indexPath.item) + " from section " +
                std::to_string(indexPath.section) + " which only contains " +
                std::to_string(oldData->numberOfItemsInSection(indexPath.section)) +
                " items before the update"
            );
        }
        if (!deletedSections.count(indexPath.section)) {
            deletes.push_back(item);
        }
    }
    const size_t newSections = newData.numberOfSections();
    std::set<size_t> insertedSections;
    std::vector<CollectionViewUpdateItem> inserts;
    for (const auto &item : insertItems_) {
        const auto indexPath = *item.indexPathAfterUpdate();
        for (const auto &move : moveItems_) {
            if (*move.indexPathAfterUpdate() == indexPath) {
                fail(
                    item.isSectionOperation()
                        ? "attempt to perform an insert and a move to the same section (" +
                              std::to_string(indexPath.section) + ")"
                        : "attempt to perform an insert and a move to the same index path (" +
                              describe(indexPath) + ")"
                );
            }
        }
        if (item.isSectionOperation()) {
            if (indexPath.section >= newSections) {
                fail(
                    "attempt to insert section " + std::to_string(indexPath.section) +
                    " but there are only " + std::to_string(newSections) + " sections after the update"
                );
            }
            insertedSections.insert(indexPath.section);
        }
    }
    for (const auto &item : insertItems_) {
        const auto indexPath = *item.indexPathAfterUpdate();
        if (item.isSectionOperation()) {
            inserts.push_back(item);
            continue;
        }
        if (indexPath.section >= newSections) {
            fail(
                "attempt to insert item " + std::to_string(indexPath.item) + " into section " +
                std::to_string(indexPath.section) + ", but there are only " + std::to_string(newSections) +
                " sections after the update"
            );
        }
        if (indexPath.item >= newData.numberOfItemsInSection(indexPath.section)) {
            fail(
                "attempt to insert item " + std::to_string(indexPath.item) + " into section " +
                std::to_string(indexPath.section) + ", but there are only " +
                std::to_string(newData.numberOfItemsInSection(indexPath.section)) + " items in section " +
                std::to_string(indexPath.section) + " after the update"
            );
        }
        if (!insertedSections.count(indexPath.section)) {
            inserts.push_back(item);
        }
    }
    std::vector<CollectionViewUpdateItem> moves;
    for (const auto &move : moveItems_) {
        const auto from = *move.indexPathBeforeUpdate();
        const auto to = *move.indexPathAfterUpdate();
        if (move.isSectionOperation()) {
            if (from.section >= oldSections) {
                fail(
                    "attempt to move section " + std::to_string(from.section) + ", but there are only " +
                    std::to_string(oldSections) + " sections before the update"
                );
            }
            if (to.section >= newSections) {
                fail(
                    "attempt to to move section " + std::to_string(from.section) + " to section " +
                    std::to_string(to.section) + ", but there are only " + std::to_string(newSections) +
                    " sections after the update"
                );
            }
        } else {
            if (from.section >= oldSections) {
                fail(
                    "attempt to move index path (" + describe(from) +
                    ") from a section that does not exist - there are only " + std::to_string(oldSections) +
                    " sections before the update"
                );
            }
            if (from.item >= oldData->numberOfItemsInSection(from.section)) {
                fail(
                    "attempt to move index path (" + describe(from) +
                    ") that does not exist - there are only " +
                    std::to_string(oldData->numberOfItemsInSection(from.section)) + " items in section " +
                    std::to_string(from.section) + " before the update"
                );
            }
            if (to.section >= newSections) {
                fail(
                    "attempt to move index path (" + describe(from) + ") to index path (" + describe(to) +
                    ") in section that does not exist - there are only " + std::to_string(newSections) +
                    " sections after the update"
                );
            }
            if (to.item >= newData.numberOfItemsInSection(to.section)) {
                fail(
                    "attempt to move index path (" + describe(from) + ") to index path (" + describe(to) +
                    ") that does not exist - there are only " +
                    std::to_string(newData.numberOfItemsInSection(to.section)) + " items in section " +
                    std::to_string(to.section) + " after the update"
                );
            }
        }
        bool duplicate = false;
        for (const auto &other : moves) {
            const auto otherFrom = *other.indexPathBeforeUpdate();
            const auto otherTo = *other.indexPathAfterUpdate();
            if (otherFrom == from && otherTo == to) {
                duplicate = true;
                break;
            }
            if (otherFrom == from) {
                fail(
                    move.isSectionOperation()
                        ? "attempt to move section " + std::to_string(from.section) + " to both section " +
                              std::to_string(otherTo.section) + " and section " + std::to_string(to.section)
                        : "attempt to move item at index path " + describe(from) + " to both " +
                              describe(otherTo) + " and " + describe(to)
                );
            }
            if (otherTo == to) {
                fail(
                    move.isSectionOperation()
                        ? "attempt to move both section " + std::to_string(otherFrom.section) +
                              " and section " + std::to_string(from.section) + " to section " +
                              std::to_string(to.section)
                        : "attempt to move both item at index path " + describe(otherFrom) + " and " +
                              describe(from) + " to " + describe(to)
                );
            }
        }
        if (!duplicate) {
            moves.push_back(move);
        }
    }

    std::vector<CollectionViewUpdateItem> allItems = deletes;
    allItems.insert(allItems.end(), moves.begin(), moves.end());
    allItems.insert(allItems.end(), inserts.begin(), inserts.end());
    currentUpdate_ = std::make_unique<CollectionViewUpdate>(allItems, std::move(oldData), newData);
    if (currentUpdate_->updatesAreInvalid()) {
        if (isConnectedToDiffableDataSource()) {
            fallBackToReloadData();
            finish();
            return;
        }
        const auto message = currentUpdate_->invalidUpdatesErrorMessage();
        collectionViewData_ = std::make_unique<CollectionViewData>(*this, layout_);
        currentUpdate_.reset();
        updateCompletionHandler_ = {};
        needsReload_ = true;
        finish();
        throw std::logic_error(message);
    }

    auto context = layout_->makeInvalidationContext();
    context->intent_ = CollectionViewLayoutInvalidationIntent::Update;
    if (!allItems.empty()) {
        context->invalidateDataSourceCounts_ = true;
    }
    context->updateItems_ = allItems;
    if (layout_->estimatesSizes()) {
        context->retainExistingSizingInfoForEstimates_ = true;
    }
    layout_->invalidateLayoutUsingContext(context);

    // Section and item count validation.
    auto &update = *currentUpdate_;
    auto &oldModel = update.oldModel();
    std::string message;
    const size_t expectedSections =
        oldSections - update.deletedSections().size() + update.insertedSections().size();
    if (expectedSections != newSections) {
        message =
            "Invalid update: invalid number of sections. The number of sections contained in the collection "
            "view "
            "after the update (" +
            std::to_string(newSections) +
            ") must be equal to the number of sections contained in the collection view before the update (" +
            std::to_string(oldSections) + "), plus or minus the number of sections inserted or deleted (" +
            std::to_string(update.insertedSections().size()) + " inserted, " +
            std::to_string(update.deletedSections().size()) + " deleted).";
    } else {
        std::map<size_t, long> deleted;
        std::map<size_t, long> inserted;
        std::map<size_t, long> movedOut;
        std::map<size_t, long> movedIn;
        for (const auto &item : deletes) {
            if (!item.isSectionOperation()) {
                ++deleted[item.indexPathBeforeUpdate()->section];
            }
        }
        for (const auto &item : inserts) {
            if (!item.isSectionOperation()) {
                ++inserted[item.indexPathAfterUpdate()->section];
            }
        }
        for (const auto &item : moves) {
            if (item.isSectionOperation()) {
                continue;
            }
            const auto from = item.indexPathBeforeUpdate()->section;
            const auto to = item.indexPathAfterUpdate()->section;
            if (update.finalSectionIndexForInitialSectionIndex(from) != to) {
                ++movedOut[from];
                ++movedIn[to];
            }
        }
        for (size_t section = 0; section < newSections && message.empty(); ++section) {
            const auto oldSection = update.initialSectionIndexForFinalSectionIndex(section);
            if (!oldSection) {
                continue;
            }
            const long after = static_cast<long>(newData.numberOfItemsInSection(section));
            const long before = static_cast<long>(oldModel.numberOfItemsInSection(*oldSection));
            const long expected =
                before + inserted[section] - deleted[*oldSection] + movedIn[section] - movedOut[*oldSection];
            if (after != expected) {
                message =
                    "Invalid update: invalid number of items in section " + std::to_string(section) +
                    ". The number of items contained in an existing section after the update (" +
                    std::to_string(after) +
                    ") must be equal to the number of items contained in that section before the update (" +
                    std::to_string(before) +
                    "), plus or minus the number of items inserted or deleted from that section (" +
                    std::to_string(inserted[section]) + " inserted, " + std::to_string(deleted[*oldSection]) +
                    " deleted) and plus or minus the number of items moved into or out of that section (" +
                    std::to_string(movedIn[section]) + " moved in, " + std::to_string(movedOut[*oldSection]) +
                    " moved out).";
            }
        }
    }
    if (!message.empty()) {
        if (isConnectedToDiffableDataSource()) {
            fallBackToReloadData();
            finish();
            return;
        }
        currentUpdate_.reset();
        updateCompletionHandler_ = {};
        needsReload_ = true;
        finish();
        throw std::logic_error(message);
    }

    // The layout receives the original deletes, inserts, reloads, and moves.
    std::vector<CollectionViewUpdateItem> layoutItems = originalDeletes;
    std::stable_sort(layoutItems.begin(), layoutItems.end(), compareIndexPaths);
    auto sortedInserts = originalInserts;
    std::stable_sort(sortedInserts.begin(), sortedInserts.end(), compareIndexPaths);
    layoutItems.insert(layoutItems.end(), sortedInserts.begin(), sortedInserts.end());
    layoutItems.insert(layoutItems.end(), reloads.begin(), reloads.end());
    auto sortedMoves = moves;
    std::stable_sort(sortedMoves.begin(), sortedMoves.end(), compareIndexPaths);
    layoutItems.insert(layoutItems.end(), sortedMoves.begin(), sortedMoves.end());

    bool needsVisibleCellsUpdate = false;
    try {
        needsVisibleCellsUpdate = updateWithItems(allItems, layoutItems);
    } catch (...) {
        currentUpdate_.reset();
        finish();
        throw;
    }
    currentUpdate_.reset();
    finish();
    if (needsVisibleCellsUpdate && scheduledUpdateVisibleCells_) {
        updateVisibleCellsNow(true);
    }
}

void CollectionView::computeVisibleContentOffsetForUpdate() {
    // Only the trailing edges are clamped, so content that shrinks under the viewport pulls the offset
    // back.
    auto &update = *currentUpdate_;
    const auto inset = adjustedContentInset();
    auto content = collectionViewData_->collectionViewContentRect();
    content = {
        content.origin.x - inset.left_,
        content.origin.y - inset.top_,
        content.size.width + inset.left_ + inset.right_,
        content.size.height + inset.top_ + inset.bottom_,
    };
    const auto current = bounds();
    update.oldContentOffset = current.origin;
    auto offset = current.origin;
    if (maxY(current) > maxY(content) && content.size.height > current.size.height) {
        offset.y -= maxY(current) - maxY(content);
    }
    if (maxX(current) > maxX(content) && content.size.width > current.size.width) {
        offset.x -= maxX(current) - maxX(content);
    }
    update.newContentOffset = offset;
}

bool CollectionView::reviseNewContentOffsetForUpdate() {
    auto &update = *currentUpdate_;
    const auto proposed = update.newContentOffset;
    auto revised = layout_->targetContentOffsetForProposedContentOffset(proposed);
    if (const auto observer = delegate()) {
        if (const auto target = observer->targetContentOffsetForProposedContentOffset(*this, revised)) {
            revised = *target;
        }
    }
    update.newContentOffset = revised;
    return std::abs(revised.x - proposed.x) >= 1e-4 || std::abs(revised.y - proposed.y) >= 1e-4;
}

void CollectionView::rebaseSelection(const CollectionViewUpdate &update) {
    // Deleted items leave the selection without delegate calls.
    const auto rebase = [&](std::set<IndexPath> &indexPaths) {
        std::set<IndexPath> rebased;
        for (const auto &indexPath : indexPaths) {
            if (const auto destination = update.finalIndexPathForInitialIndexPath(indexPath)) {
                rebased.insert(*destination);
            }
        }
        indexPaths = std::move(rebased);
    };
    rebase(selectedIndexPaths_);
    rebase(highlightedIndexPaths_);
    if (pendingSelectionIndexPath_) {
        pendingSelectionIndexPath_ = update.finalIndexPathForInitialIndexPath(*pendingSelectionIndexPath_);
    }
}

bool CollectionView::updateWithItems(
    const std::vector<CollectionViewUpdateItem> &, const std::vector<CollectionViewUpdateItem> &layoutItems
) {
    auto &update = *currentUpdate_;
    const bool animated = detail::ViewAnimationState::areAnimationsEnabled() && window() != nullptr;
    collectionViewData_->prepareToLoadData();
    layout_->prepareForCollectionViewUpdates(layoutItems, update, animated);
    rebaseSelection(update);
    collectionViewData_->validateLayoutInRect(visibleBounds());
    computeVisibleContentOffsetForUpdate();
    const bool offsetChanged = reviseNewContentOffsetForUpdate();

    if (animated) {
        update.animated = true;
        auto context = std::make_shared<UpdateAnimationContext>();
        context->completion = std::move(updateCompletionHandler_);
        updateCompletionHandler_ = {};
        const auto size = bounds().size;
        buildViewAnimations(
            *context, {update.newContentOffset.x, update.newContentOffset.y, size.width, size.height}
        );
        ++updateAnimationCount_;
        const auto newOffset = update.newContentOffset;
        const auto weak = std::weak_ptr<CollectionView>(shared_from_this());
        // One spring with a 0.3 second duration and no bounce; every view animates inside it.
        View::animateSpring(
            0.3,
            0,
            0,
            0,
            {},
            [&] {
                for (auto &animation : context->animations) {
                    ++animation.view->updateAnimationCount_;
                    applyLayoutAttributes(animation.finalAttributes, animation.view, true, false);
                }
                for (const auto &view : context->previouslyVisibleViews) {
                    if (view->updateAnimationCount_ > 0) {
                        continue;
                    }
                    reuseView(view, true);
                }
                context->previouslyVisibleViews.clear();
                if (offsetChanged || (!isDragging() && !isScrollAnimating())) {
                    auto rect = bounds();
                    rect.origin = newOffset;
                    setBounds(rect);
                }
                layout_->finalizeCollectionViewUpdate();
            },
            [weak, context](bool finished) {
                if (const auto view = weak.lock()) {
                    view->updateAnimationDidStop(context, finished);
                }
            }
        );
        return false;
    }

    // Non-animated path: surviving views are re-keyed, deleted views are reused, and the next
    // visible-cells pass applies the new attributes.
    SubviewCollection newCollection;
    std::vector<std::shared_ptr<CollectionReusableView>> deleted;
    subviewManager_->visibleViews().enumerate([&](CollectionElementCategory category,
                                                  const std::string &kind,
                                                  const IndexPath &indexPath,
                                                  const auto &view) {
        const auto newIndexPath = category == CollectionElementCategory::Cell
                                      ? update.finalIndexPathForInitialIndexPath(indexPath)
                                      : update.finalIndexPathForSupplementaryElementOfKind(kind, indexPath);
        if (!newIndexPath) {
            deleted.push_back(view);
            return;
        }
        if (view->layoutAttributes_ && view->layoutAttributes_->indexPath() != *newIndexPath) {
            auto attributes = view->layoutAttributes_->copy();
            attributes->setIndexPath(*newIndexPath);
            view->layoutAttributes_ = attributes;
        }
        newCollection.setView(view, category, kind, *newIndexPath);
    });
    subviewManager_->visibleViews() = newCollection;
    for (const auto &view : deleted) {
        if (view->updateAnimationCount_ > 0) {
            view->hiddenForReuse_ = true;
            View::performWithoutAnimation([&] { view->setHidden(true); });
            continue;
        }
        reuseView(view, true);
    }
    if (offsetChanged || update.newContentOffset != contentOffset()) {
        applyContentOffset(update.newContentOffset);
    }
    layout_->finalizeCollectionViewUpdate();
    setNeedsVisibleCellsUpdate(true, true);
    if (auto completion = std::move(updateCompletionHandler_)) {
        updateCompletionHandler_ = {};
        performAfterCurrentUpdate([completion = std::move(completion)] { completion(true); });
    }
    return isConnectedToDiffableDataSource() && window() != nullptr;
}

void CollectionView::buildViewAnimations(UpdateAnimationContext &context, ipr::Rect newVisibleBounds) {
    auto &update = *currentUpdate_;
    auto &oldModel = update.oldModel();
    auto &newModel = update.newModel();
    const SubviewCollection oldVisible = subviewManager_->visibleViews();
    SubviewCollection newCollection;
    std::set<const CollectionReusableView *> survivors;
    oldVisible.enumerate([&](CollectionElementCategory category,
                             const std::string &kind,
                             const IndexPath &indexPath,
                             const auto &view) {
        const auto newIndexPath = category == CollectionElementCategory::Cell
                                      ? update.finalIndexPathForInitialIndexPath(indexPath)
                                      : update.finalIndexPathForSupplementaryElementOfKind(kind, indexPath);
        if (newIndexPath) {
            newCollection.setView(view, category, kind, *newIndexPath);
            survivors.insert(view.get());
        }
    });
    std::set<const CollectionReusableView *> animated;
    const auto addAnimation = [&](const std::shared_ptr<CollectionReusableView> &view,
                                  CollectionElementCategory category,
                                  const std::shared_ptr<CollectionViewLayoutAttributes> &finalAttributes,
                                  bool deleteAfter) {
        if (!animated.insert(view.get()).second) {
            return;
        }
        context.animations.push_back({view, category, finalAttributes, deleteAfter, false});
    };
    const auto disappearingAttributes = [&](const std::shared_ptr<CollectionReusableView> &view,
                                            std::shared_ptr<CollectionViewLayoutAttributes> end) {
        if (!end) {
            end = view->layoutAttributes()->copy();
            end->setAlpha(0);
        }
        if (end->zIndex() != view->layoutAttributes()->zIndex()) {
            addControlledSubview(view, *end, true);
        }
        return end;
    };

    // Deletes: only displayed views animate.
    for (const auto &item : update.updateItems()) {
        if (item.updateAction() != CollectionUpdateAction::Delete) {
            continue;
        }
        const auto indexPath = *item.indexPathBeforeUpdate();
        std::vector<IndexPath> indexPaths;
        if (item.isSectionOperation()) {
            for (size_t index = 0; index < oldModel.numberOfItemsInSection(indexPath.section); ++index) {
                indexPaths.push_back({indexPath.section, index});
            }
            oldVisible.enumerate([&](CollectionElementCategory category,
                                     const std::string &kind,
                                     const IndexPath &path,
                                     const auto &view) {
                if (category == CollectionElementCategory::Cell || path.section != indexPath.section ||
                    survivors.count(view.get())) {
                    return;
                }
                const auto end =
                    category == CollectionElementCategory::SupplementaryView
                        ? layout_->finalLayoutAttributesForDisappearingSupplementaryElementOfKind(kind, path)
                        : layout_->finalLayoutAttributesForDisappearingDecorationElementOfKind(kind, path);
                addAnimation(view, category, disappearingAttributes(view, end), true);
            });
        } else {
            indexPaths.push_back(indexPath);
        }
        for (const auto &path : indexPaths) {
            const auto cell = oldVisible.view(CollectionElementCategory::Cell, {}, path);
            if (!cell || update.hasMovedItemWithSourceIndexPath(path) || !cell->layoutAttributes()) {
                continue;
            }
            const auto end = layout_->finalLayoutAttributesForDisappearingItemAtIndexPath(path);
            addAnimation(cell, CollectionElementCategory::Cell, disappearingAttributes(cell, end), true);
        }
    }

    // Inserts: a view is created only when the insert is on screen.
    for (const auto &item : update.updateItems()) {
        if (item.updateAction() != CollectionUpdateAction::Insert) {
            continue;
        }
        const auto indexPath = *item.indexPathAfterUpdate();
        std::vector<IndexPath> indexPaths;
        if (item.isSectionOperation()) {
            for (size_t index = 0; index < newModel.numberOfItemsInSection(indexPath.section); ++index) {
                indexPaths.push_back({indexPath.section, index});
            }
        } else {
            indexPaths.push_back(indexPath);
        }
        for (const auto &path : indexPaths) {
            if (update.hasMovedItemWithDestinationIndexPath(path) ||
                newCollection.view(CollectionElementCategory::Cell, {}, path)) {
                continue;
            }
            const auto finalAttributes = newModel.layoutAttributesForItemAtIndexPath(path);
            if (!finalAttributes) {
                continue;
            }
            auto start = layout_->initialLayoutAttributesForAppearingItemAtIndexPath(path);
            if (!start) {
                start = finalAttributes->copy();
                start->setAlpha(0);
            }
            if (!intersects(newVisibleBounds, unionRect(start->frame(), finalAttributes->frame())) ||
                start->isHidden() || finalAttributes->isHidden()) {
                continue;
            }
            auto initial = start->copy();
            initial->setIndexPath(path);
            const auto cell = createPreparedCell(path, initial, true);
            newCollection.setView(cell, CollectionElementCategory::Cell, {}, path);
            addAnimation(cell, CollectionElementCategory::Cell, finalAttributes, false);
        }
    }

    // Existing and newly visible items.
    const auto newAttributes = newModel.layoutAttributesForElementsInRect(newVisibleBounds);
    std::map<IndexPath, std::shared_ptr<CollectionViewLayoutAttributes>> finals;
    for (const auto &[path, view] : newCollection.cells()) {
        if (survivors.count(view.get())) {
            if (const auto attributes = newModel.layoutAttributesForItemAtIndexPath(path)) {
                finals[path] = attributes;
            }
        }
    }
    for (const auto &element : newAttributes) {
        if (element->representedElementCategory() == CollectionElementCategory::Cell &&
            update.initialIndexPathForFinalIndexPath(element->indexPath())) {
            finals.emplace(element->indexPath(), element);
        }
    }
    for (const auto &[path, finalAttributes] : finals) {
        const auto oldPath = update.initialIndexPathForFinalIndexPath(path);
        std::shared_ptr<CollectionReusableView> cell =
            oldPath ? oldVisible.view(CollectionElementCategory::Cell, {}, *oldPath) : nullptr;
        std::shared_ptr<CollectionViewLayoutAttributes> start =
            oldPath ? oldModel.layoutAttributesForItemAtIndexPath(*oldPath) : nullptr;
        if (!start && cell) {
            start = cell->layoutAttributes();
        }
        if (!start) {
            start = layout_->initialLayoutAttributesForAppearingItemAtIndexPath(path);
        }
        if (!start) {
            start = finalAttributes->copy();
            start->setAlpha(0);
        }
        if (!intersects(newVisibleBounds, unionRect(start->frame(), finalAttributes->frame()))) {
            continue;
        }
        if (!cell) {
            if (start->isHidden() && finalAttributes->isHidden()) {
                continue;
            }
            auto initial = start->copy();
            initial->setIndexPath(path);
            cell = createPreparedCell(path, initial, true);
            newCollection.setView(cell, CollectionElementCategory::Cell, {}, path);
        }
        if (interactiveMovement_ && cell == interactiveMovement_->cell) {
            // The moving item follows the target position instead of its layout attributes.
            continue;
        }
        addAnimation(cell, CollectionElementCategory::Cell, finalAttributes, false);
    }

    // Existing, deleted and newly visible supplementary and decoration views.
    oldVisible.enumerate([&](CollectionElementCategory category,
                             const std::string &kind,
                             const IndexPath &indexPath,
                             const auto &view) {
        if (category == CollectionElementCategory::Cell || animated.count(view.get())) {
            return;
        }
        const auto newIndexPath = update.finalIndexPathForSupplementaryElementOfKind(kind, indexPath);
        std::shared_ptr<CollectionViewLayoutAttributes> finalAttributes;
        if (newIndexPath) {
            finalAttributes =
                category == CollectionElementCategory::SupplementaryView
                    ? newModel.layoutAttributesForSupplementaryElementOfKind(kind, *newIndexPath)
                    : newModel.layoutAttributesForDecorationViewOfKind(kind, *newIndexPath);
        }
        if (finalAttributes && !finalAttributes->isHidden()) {
            addAnimation(view, category, finalAttributes, false);
            return;
        }
        if (newIndexPath) {
            newCollection.removeView(category, kind, *newIndexPath);
        }
        const auto end =
            category == CollectionElementCategory::SupplementaryView
                ? layout_->finalLayoutAttributesForDisappearingSupplementaryElementOfKind(kind, indexPath)
                : layout_->finalLayoutAttributesForDisappearingDecorationElementOfKind(kind, indexPath);
        addAnimation(view, category, disappearingAttributes(view, end), true);
    });
    for (const auto &element : newAttributes) {
        const auto category = element->representedElementCategory();
        if (category == CollectionElementCategory::Cell || element->isHidden()) {
            continue;
        }
        const auto &kind = element->representedElementKind();
        if (newCollection.view(category, kind, element->indexPath())) {
            continue;
        }
        const auto oldPath = update.initialIndexPathForSupplementaryElementOfKind(kind, element->indexPath());
        std::shared_ptr<CollectionViewLayoutAttributes> start;
        if (oldPath) {
            start = category == CollectionElementCategory::SupplementaryView
                        ? oldModel.layoutAttributesForSupplementaryElementOfKind(kind, *oldPath)
                        : oldModel.layoutAttributesForDecorationViewOfKind(kind, *oldPath);
        }
        if (!start) {
            start = category == CollectionElementCategory::SupplementaryView
                        ? layout_->initialLayoutAttributesForAppearingSupplementaryElementOfKind(
                              kind, element->indexPath()
                          )
                        : layout_->initialLayoutAttributesForAppearingDecorationElementOfKind(
                              kind, element->indexPath()
                          );
        }
        if (!start) {
            start = element->copy();
            start->setAlpha(0);
        }
        auto initial = start->copy();
        initial->setIndexPath(element->indexPath());
        const auto view = category == CollectionElementCategory::SupplementaryView
                              ? createPreparedSupplementaryView(initial)
                              : createDecorationView(initial);
        newCollection.setView(view, category, kind, element->indexPath());
        addAnimation(view, category, element, false);
    }

    for (const auto &view : oldVisible.allViews()) {
        if (!animated.count(view.get()) && !newCollection.containsView(view.get())) {
            context.previouslyVisibleViews.push_back(view);
        }
    }
    for (const auto &view : oldVisible.allViews()) {
        if (!animated.count(view.get()) && newCollection.containsView(view.get())) {
            // A surviving view that no animation covers keeps its place until the next pass.
            continue;
        }
    }
    subviewManager_->visibleViews() = newCollection;
}

void CollectionView::updateAnimationDidStop(
    const std::shared_ptr<UpdateAnimationContext> &context, bool finished
) {
    const auto lifetime = shared_from_this();
    if (updateAnimationCount_ > 0) {
        --updateAnimationCount_;
    }
    for (auto &animation : context->animations) {
        auto &view = animation.view;
        if (view->updateAnimationCount_ > 0) {
            --view->updateAnimationCount_;
        }
        if (view->updateAnimationCount_ > 0) {
            continue;
        }
        const auto &attributes = animation.finalAttributes;
        if (animation.deleteAfterAnimation) {
            if (!subviewManager_->visibleViews().containsView(view.get())) {
                reuseView(view, true);
            }
            continue;
        }
        const bool invalid =
            needsReload_ || (animation.category == CollectionElementCategory::Cell &&
                             !collectionViewData_->isIndexPathValid(attributes->indexPath()));
        if (invalid || !intersects(
                           view->layoutAttributes() ? view->layoutAttributes()->frame() : attributes->frame(),
                           visibleBounds()
                       )) {
            if (interactiveMovement_ && interactiveMovement_->cell == view) {
                continue;
            }
            subviewManager_->visibleViews().removeView(
                animation.category, attributes->representedElementKind(), attributes->indexPath()
            );
            reuseView(view, true);
        }
    }
    setContentSizeFromLayout(collectionViewData_->collectionViewContentRect().size);
    if (context->completion) {
        const auto completion = std::move(context->completion);
        context->completion = {};
        completion(finished);
    }
    setNeedsVisibleCellsUpdate(true, true);
}

void CollectionView::performAfterCurrentUpdate(std::function<void()> completion) {
    pendingCompletions_.push_back(std::move(completion));
    setNeedsAnimationUpdate();
}

bool CollectionView::advanceAnimations(double timestamp) {
    const bool scrolling = ScrollView::advanceAnimations(timestamp);
    if (!pendingCompletions_.empty()) {
        const auto completions = std::move(pendingCompletions_);
        pendingCompletions_.clear();
        for (const auto &completion : completions) {
            completion();
        }
    }
    return scrolling || !pendingCompletions_.empty();
}

} // namespace uiui
