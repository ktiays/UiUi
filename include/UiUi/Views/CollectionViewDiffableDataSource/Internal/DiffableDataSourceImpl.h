//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionView.h"
#include "UiUi/Views/CollectionViewDiffableDataSource/Internal/DiffableDataSourceState.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace uiui::detail::diffable {

// The section and item changes between two states, as collection view update items: an identifier diff
// with move inference over the flat item order and over the sections, plus moves for items whose section
// changed while their flat order did not.
std::vector<CollectionViewUpdateItem> differenceBetweenStates(const State &before, const State &after);

// The type-erased engine behind CollectionViewDiffableDataSource, __UIDiffableDataSource: the
// committed state, the view updater and the providers. The data source methods answer from the
// committed state, which a batch update replaces at the start of its updates.
class CollectionViewDiffableDataSourceBase : public CollectionViewDataSource {
    public:
    using CellProvider = std::function<
        std::shared_ptr<CollectionViewCell>(CollectionView &, const IndexPath &, const Identifier &)>;
    using SupplementaryViewProvider = std::function<
        std::shared_ptr<CollectionReusableView>(CollectionView &, const std::string &, const IndexPath &)>;
    using Completion = std::function<void()>;

    struct ReorderingHandlers {
        std::function<bool(const Identifier &)> canReorderItem;
        std::function<void(const SnapshotStorage &initial, const SnapshotStorage &final)> willReorder;
        std::function<void(const SnapshotStorage &initial, const SnapshotStorage &final)> didReorder;
    };

    CollectionViewDiffableDataSourceBase(
        const std::shared_ptr<CollectionView> &collectionView, CellProvider cellProvider
    );

    ~CollectionViewDiffableDataSourceBase() override;

    size_t numberOfSections(CollectionView &collectionView) override;

    size_t numberOfItemsInSection(CollectionView &collectionView, size_t section) override;

    std::shared_ptr<CollectionViewCell>
    cellForItemAtIndexPath(CollectionView &collectionView, const IndexPath &indexPath) override;

    std::shared_ptr<CollectionReusableView> viewForSupplementaryElementOfKind(
        CollectionView &collectionView, const std::string &kind, const IndexPath &indexPath
    ) override;

    bool canMoveItemAtIndexPath(CollectionView &collectionView, const IndexPath &indexPath) override;

    void moveItemAtIndexPath(
        CollectionView &collectionView, const IndexPath &source, const IndexPath &destination
    ) override;

    protected:
    void applyStorage(const SnapshotStorage &snapshot, bool animatingDifferences, Completion completion);

    void applyStorageUsingReloadData(const SnapshotStorage &snapshot, Completion completion);

    SnapshotStorage currentStorage() const {
        return SnapshotStorage(state_);
    }

    const State &state() const {
        return *state_;
    }

    void setSupplementaryViewProviderInternal(SupplementaryViewProvider provider) {
        supplementaryViewProvider_ = std::move(provider);
    }

    ReorderingHandlers reorderingHandlers_;

    private:
    enum class CommitResult { BatchUpdates, ReloadData };

    // Commits the new state at the start of the batch update and issues the moves, then section and item
    // changes.
    CommitResult performUpdate(
        CollectionView &collectionView,
        const std::vector<CollectionViewUpdateItem> &updates,
        std::shared_ptr<const State> state,
        bool animated,
        Completion completion
    );

    void
    performViewUpdates(CollectionView &collectionView, const std::vector<CollectionViewUpdateItem> &updates);

    std::vector<CollectionViewUpdateItem>
    reloadUpdates(const SnapshotStorage &snapshot, const State &finalState) const;

    std::weak_ptr<CollectionView> collectionView_;
    CellProvider cellProvider_;
    SupplementaryViewProvider supplementaryViewProvider_;
    std::shared_ptr<const State> state_;
    bool hasPerformedInitialUpdate_ = false;
    bool applying_ = false;
};

} // namespace uiui::detail::diffable
