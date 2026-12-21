//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionViewDiffableDataSource/DiffableDataSourceSectionSnapshot.h"
#include "UiUi/Views/CollectionViewDiffableDataSource/DiffableDataSourceSnapshot.h"
#include "UiUi/Views/CollectionViewDiffableDataSource/Internal/DiffableDataSourceImpl.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace uiui {

// A data source that displays snapshots and animates the differences between them,
// UICollectionViewDiffableDataSource. Create it with make(), which installs it as the collection
// view's data source; the collection view holds it weakly, so keep a reference.
//
// Apply snapshots on the owning UI thread. apply() is synchronous: the state and the collection
// view's model are replaced before it returns, and the completion runs when the update animation
// ends. Applying a snapshot from inside another apply throws.
template <class SectionIdentifier, class ItemIdentifier>
class CollectionViewDiffableDataSource : public detail::diffable::CollectionViewDiffableDataSourceBase {
    public:
    using Snapshot = DiffableDataSourceSnapshot<SectionIdentifier, ItemIdentifier>;
    using SectionSnapshot = DiffableDataSourceSectionSnapshot<ItemIdentifier>;
    using CellProvider = std::function<
        std::shared_ptr<CollectionViewCell>(CollectionView &, const IndexPath &, const ItemIdentifier &)>;
    using SupplementaryViewProvider = std::function<
        std::shared_ptr<CollectionReusableView>(CollectionView &, const std::string &, const IndexPath &)>;

    // UICollectionViewDiffableDataSourceReorderingHandlers. Without canReorderItem no item can move.
    struct ReorderingHandlers {
        std::function<bool(const ItemIdentifier &)> canReorderItem;
        std::function<void(const Snapshot &initial, const Snapshot &final)> willReorder;
        std::function<void(const Snapshot &initial, const Snapshot &final)> didReorder;
    };

    static std::shared_ptr<CollectionViewDiffableDataSource>
    make(const std::shared_ptr<CollectionView> &collectionView, CellProvider cellProvider) {
        auto dataSource =
            std::make_shared<CollectionViewDiffableDataSource>(collectionView, std::move(cellProvider));
        collectionView->setDataSource(dataSource);
        return dataSource;
    }

    CollectionViewDiffableDataSource(
        const std::shared_ptr<CollectionView> &collectionView, CellProvider cellProvider
    )
        : CollectionViewDiffableDataSourceBase(collectionView, erase(std::move(cellProvider))) {}

    void setSupplementaryViewProvider(SupplementaryViewProvider provider) {
        setSupplementaryViewProviderInternal(std::move(provider));
    }

    // Animates the differences, or applies them without animation. The first apply without animation
    // reloads the collection view and calls the completion before returning.
    void
    apply(const Snapshot &snapshot, bool animatingDifferences = true, std::function<void()> completion = {}) {
        applyStorage(snapshot.storage_, animatingDifferences, std::move(completion));
    }

    // Replaces the state and reloads the collection view without diffing.
    void applySnapshotUsingReloadData(const Snapshot &snapshot, std::function<void()> completion = {}) {
        applyStorageUsingReloadData(snapshot.storage_, std::move(completion));
    }

    // Replaces the items of one section with the visible items of a section snapshot, appending the
    // section when the snapshot has no such section.
    void apply(
        const SectionSnapshot &sectionSnapshot,
        const SectionIdentifier &section,
        bool animatingDifferences = true,
        std::function<void()> completion = {}
    ) {
        auto full = snapshot();
        if (full.indexOfSection(section)) {
            full.deleteItems(full.itemIdentifiersInSection(section));
        } else {
            full.appendSections({section});
        }
        full.appendItems(sectionSnapshot.visibleItems(), section);
        sectionSnapshots_[detail::diffable::Identifier::make(section)] = sectionSnapshot;
        apply(full, animatingDifferences, std::move(completion));
    }

    // The section snapshot last applied to the section, or a flat snapshot of its items.
    SectionSnapshot snapshotForSection(const SectionIdentifier &section) const {
        const auto found = sectionSnapshots_.find(detail::diffable::Identifier::make(section));
        if (found != sectionSnapshots_.end()) {
            return found->second;
        }
        SectionSnapshot flat;
        flat.appendItems(snapshot().itemIdentifiersInSection(section));
        return flat;
    }

    // A snapshot of the current state.
    Snapshot snapshot() const {
        return Snapshot(currentStorage());
    }

    std::optional<ItemIdentifier> itemIdentifierForIndexPath(const IndexPath &indexPath) const {
        const auto *item = state().itemForIndexPath(indexPath);
        return item ? std::optional<ItemIdentifier>(item->template value<ItemIdentifier>()) : std::nullopt;
    }

    std::optional<IndexPath> indexPathForItemIdentifier(const ItemIdentifier &item) const {
        return state().indexPathForItem(detail::diffable::Identifier::make(item));
    }

    std::optional<SectionIdentifier> sectionIdentifierForIndex(size_t index) const {
        if (index >= state().sections.size()) {
            return std::nullopt;
        }
        return state().sections[index].template value<SectionIdentifier>();
    }

    std::optional<size_t> indexForSectionIdentifier(const SectionIdentifier &section) const {
        return state().sections.indexOf(detail::diffable::Identifier::make(section));
    }

    void setReorderingHandlers(ReorderingHandlers handlers) {
        auto &erased = reorderingHandlers_;
        erased = {};
        if (handlers.canReorderItem) {
            erased.canReorderItem = [handler =
                                         handlers.canReorderItem](const detail::diffable::Identifier &item) {
                return handler(item.template value<ItemIdentifier>());
            };
        }
        if (handlers.willReorder) {
            erased.willReorder = [handler = handlers.willReorder](const auto &initial, const auto &final) {
                handler(Snapshot(initial), Snapshot(final));
            };
        }
        if (handlers.didReorder) {
            erased.didReorder = [handler = handlers.didReorder](const auto &initial, const auto &final) {
                handler(Snapshot(initial), Snapshot(final));
            };
        }
    }

    private:
    static detail::diffable::CollectionViewDiffableDataSourceBase::CellProvider erase(CellProvider provider) {
        if (!provider) {
            return {};
        }
        return [provider = std::move(provider)](
                   CollectionView &view, const IndexPath &indexPath, const detail::diffable::Identifier &item
               ) { return provider(view, indexPath, item.template value<ItemIdentifier>()); };
    }

    std::unordered_map<detail::diffable::Identifier, SectionSnapshot, detail::diffable::IdentifierHash>
        sectionSnapshots_;
};

} // namespace uiui
