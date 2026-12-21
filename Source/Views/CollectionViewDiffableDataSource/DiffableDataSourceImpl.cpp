//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionViewDiffableDataSource/Internal/DiffableDataSourceImpl.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <unordered_set>

namespace uiui {

bool CollectionView::isConnectedToDiffableDataSource() const {
    return dynamic_cast<const detail::diffable::CollectionViewDiffableDataSourceBase *>(
               dataSource_.lock().get()
           ) != nullptr;
}

namespace detail::diffable {
namespace {

// Result of an ordered identifier diff with move inference.
struct IdentifierDifference {
    std::vector<size_t> insertedIndexes;
    std::vector<size_t> deletedIndexes;
    std::vector<std::pair<size_t, size_t>> moves;
};

// Identifiers are unique, so the longest common subsequence is the longest increasing run of the
// destination indexes in source order; every other common identifier moves.
IdentifierDifference
identifierDifference(const OrderedIdentifierSet &before, const OrderedIdentifierSet &after) {
    IdentifierDifference difference;
    std::vector<std::pair<size_t, size_t>> common;
    for (size_t index = 0; index < before.size(); ++index) {
        if (const auto destination = after.indexOf(before[index])) {
            common.emplace_back(index, *destination);
        } else {
            difference.deletedIndexes.push_back(index);
        }
    }
    for (size_t index = 0; index < after.size(); ++index) {
        if (!before.contains(after[index])) {
            difference.insertedIndexes.push_back(index);
        }
    }
    std::vector<size_t> tails;
    std::vector<size_t> tailIndexes;
    std::vector<std::optional<size_t>> previous(common.size());
    for (size_t position = 0; position < common.size(); ++position) {
        const size_t value = common[position].second;
        const auto slot = std::lower_bound(tails.begin(), tails.end(), value);
        const size_t length = static_cast<size_t>(slot - tails.begin());
        if (length > 0) {
            previous[position] = tailIndexes[length - 1];
        }
        if (slot == tails.end()) {
            tails.push_back(value);
            tailIndexes.push_back(position);
        } else {
            *slot = value;
            tailIndexes[length] = position;
        }
    }
    std::vector<bool> stable(common.size(), false);
    if (!tailIndexes.empty()) {
        for (std::optional<size_t> position = tailIndexes.back(); position; position = previous[*position]) {
            stable[*position] = true;
        }
    }
    for (size_t position = 0; position < common.size(); ++position) {
        if (!stable[position]) {
            difference.moves.push_back(common[position]);
        }
    }
    return difference;
}

IndexPath sectionPath(size_t section) {
    return {section, IndexPath::NotFound};
}

} // namespace

std::vector<CollectionViewUpdateItem> differenceBetweenStates(const State &before, const State &after) {
    const auto items = identifierDifference(before.items, after.items);
    auto moves = items.moves;

    // An item whose section changed although its flat order did not moves too.
    const bool itemsUnchanged =
        items.insertedIndexes.empty() && items.deletedIndexes.empty() && items.moves.empty();
    if (!after.items.empty() &&
        !(itemsUnchanged && before.ranges == after.ranges && before.sections == after.sections)) {
        std::set<size_t> moved;
        for (const auto &[from, to] : moves) {
            moved.insert(from);
        }
        for (size_t index = 0; index < before.items.size(); ++index) {
            if (moved.count(index)) {
                continue;
            }
            const auto destination = after.items.indexOf(before.items[index]);
            if (!destination) {
                continue;
            }
            const auto &beforeSection = before.sections[*before.ranges.sectionForGlobalIndex(index)];
            const auto &afterSection = after.sections[*after.ranges.sectionForGlobalIndex(*destination)];
            if (!(beforeSection == afterSection)) {
                moves.emplace_back(index, *destination);
            }
        }
    }

    const auto sections = identifierDifference(before.sections, after.sections);
    std::set<size_t> insertedSections(sections.insertedIndexes.begin(), sections.insertedIndexes.end());
    std::set<size_t> deletedSections(sections.deletedIndexes.begin(), sections.deletedIndexes.end());
    std::vector<CollectionViewUpdateItem> sectionUpdates;
    for (const auto section : sections.insertedIndexes) {
        sectionUpdates.emplace_back(std::nullopt, sectionPath(section), CollectionUpdateAction::Insert);
    }
    for (const auto section : sections.deletedIndexes) {
        sectionUpdates.emplace_back(sectionPath(section), std::nullopt, CollectionUpdateAction::Delete);
    }
    for (const auto &[from, to] : sections.moves) {
        if (from == to) {
            sectionUpdates.emplace_back(sectionPath(from), std::nullopt, CollectionUpdateAction::Delete);
            sectionUpdates.emplace_back(std::nullopt, sectionPath(to), CollectionUpdateAction::Insert);
            deletedSections.insert(from);
            insertedSections.insert(to);
        } else {
            sectionUpdates.emplace_back(sectionPath(from), sectionPath(to), CollectionUpdateAction::Move);
        }
    }

    std::vector<CollectionViewUpdateItem> updates;
    for (const auto index : items.insertedIndexes) {
        const auto indexPath = *after.ranges.indexPathForGlobalIndex(index);
        if (!insertedSections.count(indexPath.section)) {
            updates.emplace_back(std::nullopt, indexPath, CollectionUpdateAction::Insert);
        }
    }
    for (const auto index : items.deletedIndexes) {
        const auto indexPath = *before.ranges.indexPathForGlobalIndex(index);
        if (!deletedSections.count(indexPath.section)) {
            updates.emplace_back(indexPath, std::nullopt, CollectionUpdateAction::Delete);
        }
    }
    for (const auto &[from, to] : moves) {
        const auto source = before.ranges.indexPathForGlobalIndex(from);
        const auto destination = after.ranges.indexPathForGlobalIndex(to);
        if (!source || !destination) {
            throw std::logic_error("Failed to convert global index to indexPath.");
        }
        if (insertedSections.count(destination->section)) {
            if (!deletedSections.count(source->section)) {
                updates.emplace_back(source, std::nullopt, CollectionUpdateAction::Delete);
            }
        } else if (deletedSections.count(source->section)) {
            updates.emplace_back(std::nullopt, destination, CollectionUpdateAction::Insert);
        } else {
            updates.emplace_back(source, destination, CollectionUpdateAction::Move);
        }
    }
    updates.insert(updates.end(), sectionUpdates.begin(), sectionUpdates.end());
    return updates;
}

CollectionViewDiffableDataSourceBase::CollectionViewDiffableDataSourceBase(
    const std::shared_ptr<CollectionView> &collectionView, CellProvider cellProvider
)
    : collectionView_(collectionView), cellProvider_(std::move(cellProvider)),
      state_(std::make_shared<State>()) {
    if (!cellProvider_) {
        throw std::invalid_argument("CollectionViewDiffableDataSource requires a cell provider");
    }
}

CollectionViewDiffableDataSourceBase::~CollectionViewDiffableDataSourceBase() = default;

size_t CollectionViewDiffableDataSourceBase::numberOfSections(CollectionView &) {
    return state_->ranges.numberOfSections();
}

size_t CollectionViewDiffableDataSourceBase::numberOfItemsInSection(CollectionView &, size_t section) {
    if (section >= state_->ranges.numberOfSections()) {
        throw std::out_of_range("Section index is out of range for the diffable data source snapshot");
    }
    return state_->ranges.numberOfItemsInSection(section);
}

std::shared_ptr<CollectionViewCell> CollectionViewDiffableDataSourceBase::cellForItemAtIndexPath(
    CollectionView &collectionView, const IndexPath &indexPath
) {
    // -[__UIDiffableDataSource collectionView:cellForItemAtIndexPath:].
    const auto *item = state_->itemForIndexPath(indexPath);
    if (!item) {
        throw std::out_of_range(
            "CollectionViewDiffableDataSource has no item identifier at the requested index path"
        );
    }
    auto cell = cellProvider_(collectionView, indexPath, *item);
    if (!cell) {
        throw std::logic_error(
            "CollectionViewDiffableDataSource cell provider returned null for index path (" +
            std::to_string(indexPath.section) + " - " + std::to_string(indexPath.item) +
            "), which is not allowed. You must always return a cell to the collection view"
        );
    }
    return cell;
}

std::shared_ptr<CollectionReusableView>
CollectionViewDiffableDataSourceBase::viewForSupplementaryElementOfKind(
    CollectionView &collectionView, const std::string &kind, const IndexPath &indexPath
) {
    // -[__UIDiffableDataSource collectionView:viewForSupplementaryElementOfKind:atIndexPath:].
    if (!supplementaryViewProvider_) {
        throw std::logic_error(
            "CollectionViewDiffableDataSource requires a supplementary view provider for element kind '" +
            kind + "'"
        );
    }
    auto view = supplementaryViewProvider_(collectionView, kind, indexPath);
    if (!view) {
        throw std::logic_error(
            "CollectionViewDiffableDataSource supplementary view provider returned null for element kind '" +
            kind + "', which is not allowed. You must always return a view to the collection view"
        );
    }
    return view;
}

bool CollectionViewDiffableDataSourceBase::canMoveItemAtIndexPath(
    CollectionView &, const IndexPath &indexPath
) {
    // CanMoveItemAtIndexPath:: not reorderable without a handler.
    const auto *item = state_->itemForIndexPath(indexPath);
    return item && reorderingHandlers_.canReorderItem && reorderingHandlers_.canReorderItem(*item);
}

void CollectionViewDiffableDataSourceBase::moveItemAtIndexPath(
    CollectionView &, const IndexPath &source, const IndexPath &destination
) {
    // _commitReorderingForItemAtIndexPath:toDestinationIndexPath:: the collection view already shows the
    // move, so only the state changes.
    const auto *item = state_->itemForIndexPath(source);
    if (!item) {
        return;
    }
    const auto identifier = *item;
    auto final = std::make_shared<State>(*state_);
    const auto from = *final->items.indexOf(identifier);
    final->items.erase(from);
    final->ranges.setCount(source.section, final->ranges.numberOfItemsInSection(source.section) - 1);
    const auto range = final->ranges.rangeForSection(destination.section);
    final->items.insert(range.location + std::min(destination.item, range.length), {identifier});
    final->ranges.setCount(
        destination.section, final->ranges.numberOfItemsInSection(destination.section) + 1
    );
    final->generation = State::nextGeneration();
    const SnapshotStorage initial(state_);
    const SnapshotStorage finished(final);
    if (reorderingHandlers_.willReorder) {
        reorderingHandlers_.willReorder(initial, finished);
    }
    state_ = final;
    if (reorderingHandlers_.didReorder) {
        reorderingHandlers_.didReorder(initial, finished);
    }
}

std::vector<CollectionViewUpdateItem> CollectionViewDiffableDataSourceBase::reloadUpdates(
    const SnapshotStorage &snapshot, const State &finalState
) const {
    // _validReloadOrReconfigureViewUpdatesInSnapshot:: addressed in final coordinates.
    std::vector<CollectionViewUpdateItem> updates;
    for (const auto &update : snapshot.pendingUpdates()) {
        if (update.action != SnapshotUpdate::Action::Reload) {
            continue;
        }
        for (const auto &identifier : update.identifiers) {
            if (update.isSectionOperation) {
                if (const auto section = finalState.sections.indexOf(identifier)) {
                    updates.emplace_back(
                        sectionPath(*section), sectionPath(*section), CollectionUpdateAction::Reload
                    );
                }
                continue;
            }
            if (const auto indexPath = finalState.indexPathForItem(identifier)) {
                CollectionViewUpdateItem item(indexPath, std::nullopt, CollectionUpdateAction::Reload);
                item.setReconfigure(update.reconfigure);
                updates.push_back(item);
            }
        }
    }
    return updates;
}

void CollectionViewDiffableDataSourceBase::applyStorage(
    const SnapshotStorage &snapshot, bool animatingDifferences, Completion completion
) {
    // -[__UIDiffableDataSource _onApplyQueue_applyDifferencesFromSnapshot:...].
    if (applying_) {
        throw std::logic_error(
            "Deadlock detected: attempted to apply a snapshot to diffable data source while it was already "
            "applying a "
            "snapshot. Make sure you are not applying a snapshot as a side effect of updates from (i.e. "
            "underneath) "
            "another snapshot apply call."
        );
    }
    applying_ = true;

    struct Reset {
        bool &flag;

        ~Reset() {
            flag = false;
        }
    } reset{applying_};

    std::vector<CollectionViewUpdateItem> updates;
    State finalState;
    const auto &pending = snapshot.pendingUpdates();
    if (snapshot.state().generation == state_->generation && pending.size() == 1) {
        // _canApplySnapshotUpdateWithoutDiffing:: one mutation of the current state is replayed instead of
        // diffed.
        finalState = *state_;
        applyUpdate(finalState, pending.front(), &updates);
    } else {
        updates = differenceBetweenStates(*state_, snapshot.state());
        finalState = snapshot.state();
    }
    finalState.generation = State::nextGeneration();
    auto committed = std::make_shared<const State>(std::move(finalState));
    const auto view = collectionView_.lock();
    if (!view) {
        state_ = committed;
        if (completion) {
            completion();
        }
        return;
    }
    const auto reloads = reloadUpdates(snapshot, *committed);
    const auto result = performUpdate(
        *view, updates, committed, animatingDifferences, reloads.empty() ? completion : Completion{}
    );
    if (reloads.empty()) {
        return;
    }
    if (result == CommitResult::ReloadData) {
        if (completion) {
            view->performAfterCurrentUpdate(completion);
        }
        return;
    }
    // Reloads and reconfigures run as a second batch update in final coordinates; the completion belongs
    // to it.
    const auto batch = [&] {
        view->performingInternalBatchUpdates_ = true;
        try {
            view->performBatchUpdates(
                [&] { performViewUpdates(*view, reloads); },
                [completion](bool) {
                    if (completion) {
                        completion();
                    }
                }
            );
        } catch (...) {
            view->performingInternalBatchUpdates_ = false;
            throw;
        }
        view->performingInternalBatchUpdates_ = false;
    };
    if (animatingDifferences) {
        batch();
    } else {
        View::performWithoutAnimation(batch);
    }
}

void CollectionViewDiffableDataSourceBase::applyStorageUsingReloadData(
    const SnapshotStorage &snapshot, Completion completion
) {
    // -[__UIDiffableDataSource reloadFromSnapshot:completion:].
    auto committed = std::make_shared<State>(snapshot.state());
    committed->generation = State::nextGeneration();
    state_ = committed;
    hasPerformedInitialUpdate_ = true;
    if (const auto view = collectionView_.lock()) {
        view->reloadData();
        if (view->window()) {
            view->layoutIfNeeded();
        }
    }
    if (completion) {
        completion();
    }
}

CollectionViewDiffableDataSourceBase::CommitResult CollectionViewDiffableDataSourceBase::performUpdate(
    CollectionView &view,
    const std::vector<CollectionViewUpdateItem> &updates,
    std::shared_ptr<const State> state,
    bool animated,
    Completion completion
) {
    const bool wasInitial = !hasPerformedInitialUpdate_;
    hasPerformedInitialUpdate_ = true;
    const auto batch = [&] {
        state_ = state;
        performViewUpdates(view, updates);
    };
    const auto batchCompletion = [completion](bool) {
        if (completion) {
            completion();
        }
    };
    auto result = CommitResult::BatchUpdates;
    const bool internal = std::exchange(view.performingInternalBatchUpdates_, true);
    try {
        if (animated && detail::ViewAnimationState::areAnimationsEnabled()) {
            view.performBatchUpdates(batch, batchCompletion);
        } else {
            View::performWithoutAnimation([&] {
                if (wasInitial) {
                    // The first non-animated apply reloads, and its completion runs synchronously.
                    state_ = state;
                    view.reloadData();
                    result = CommitResult::ReloadData;
                    if (completion) {
                        completion();
                    }
                } else {
                    view.performBatchUpdates(batch, batchCompletion);
                }
            });
        }
    } catch (...) {
        view.performingInternalBatchUpdates_ = internal;
        throw;
    }
    view.performingInternalBatchUpdates_ = internal;
    return result;
}

void CollectionViewDiffableDataSourceBase::performViewUpdates(
    CollectionView &view, const std::vector<CollectionViewUpdateItem> &updates
) {
    // Moves first, in order, then reloaded, deleted and inserted sections, then reconfigured, reloaded,
    // deleted and inserted items.
    std::vector<size_t> reloadSections;
    std::vector<size_t> deleteSections;
    std::vector<size_t> insertSections;
    std::vector<IndexPath> reconfigureItems;
    std::vector<IndexPath> reloadItems;
    std::vector<IndexPath> deleteItems;
    std::vector<IndexPath> insertItems;
    for (const auto &update : updates) {
        const bool section = update.isSectionOperation();
        switch (update.updateAction()) {
            case CollectionUpdateAction::Move:
                if (section) {
                    view.moveSection(
                        update.indexPathBeforeUpdate()->section, update.indexPathAfterUpdate()->section
                    );
                } else {
                    view.moveItemAtIndexPath(*update.indexPathBeforeUpdate(), *update.indexPathAfterUpdate());
                }
                break;
            case CollectionUpdateAction::Reload:
                if (section) {
                    reloadSections.push_back(update.indexPathBeforeUpdate()->section);
                } else if (update.isReconfigure()) {
                    reconfigureItems.push_back(*update.indexPathBeforeUpdate());
                } else {
                    reloadItems.push_back(*update.indexPathBeforeUpdate());
                }
                break;
            case CollectionUpdateAction::Delete:
                if (section) {
                    deleteSections.push_back(update.indexPathBeforeUpdate()->section);
                } else {
                    deleteItems.push_back(*update.indexPathBeforeUpdate());
                }
                break;
            case CollectionUpdateAction::Insert:
                if (section) {
                    insertSections.push_back(update.indexPathAfterUpdate()->section);
                } else {
                    insertItems.push_back(*update.indexPathAfterUpdate());
                }
                break;
            case CollectionUpdateAction::None:
                break;
        }
    }
    if (!reloadSections.empty()) {
        view.reloadSections(reloadSections);
    }
    if (!deleteSections.empty()) {
        view.deleteSections(deleteSections);
    }
    if (!insertSections.empty()) {
        view.insertSections(insertSections);
    }
    if (!reconfigureItems.empty()) {
        view.reconfigureItemsAtIndexPaths(reconfigureItems);
    }
    if (!reloadItems.empty()) {
        view.reloadItemsAtIndexPaths(reloadItems);
    }
    if (!deleteItems.empty()) {
        view.deleteItemsAtIndexPaths(deleteItems);
    }
    if (!insertItems.empty()) {
        view.insertItemsAtIndexPaths(insertItems);
    }
}

} // namespace detail::diffable
} // namespace uiui
