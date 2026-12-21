//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionViewUpdateItem.h"
#include "UiUi/Views/CollectionView/IndexPath.h"
#include "UiUi/Views/CollectionViewDiffableDataSource/Internal/DiffableIdentifier.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace uiui::detail::diffable {

// An ordered set of identifiers with constant-time lookup, the NSOrderedSet UIKit's state uses.
class OrderedIdentifierSet {
    public:
    size_t size() const {
        return values_.size();
    }

    bool empty() const {
        return values_.empty();
    }

    const Identifier &operator[](size_t index) const {
        return values_[index];
    }

    const std::vector<Identifier> &values() const {
        return values_;
    }

    std::optional<size_t> indexOf(const Identifier &identifier) const;

    bool contains(const Identifier &identifier) const {
        return indexOf(identifier).has_value();
    }

    // Inserts the identifiers at `index` in order. The caller guarantees none is present.
    void insert(size_t index, const std::vector<Identifier> &identifiers);

    void erase(size_t index, size_t count = 1);

    void clear();

    // Moves `count` identifiers starting at `from` so the first one lands at `to` in the result.
    void move(size_t from, size_t count, size_t to);

    bool operator==(const OrderedIdentifierSet &other) const {
        return values_ == other.values_;
    }

    private:
    void updateIndexes() const;

    std::vector<Identifier> values_;
    mutable std::unordered_map<Identifier, size_t, IdentifierHash> indexes_;
    mutable bool indexesValid_ = true;
};

class SectionRanges {
    public:
    struct Range {
        size_t location = 0;
        size_t length = 0;

        bool operator==(const Range &) const = default;
    };

    size_t numberOfSections() const {
        return counts_.size();
    }

    size_t numberOfItems() const {
        return total_;
    }

    size_t numberOfItemsInSection(size_t section) const {
        return counts_[section];
    }

    Range rangeForSection(size_t section) const {
        return {starts_[section], counts_[section]};
    }

    std::optional<size_t> sectionForGlobalIndex(size_t index) const;

    std::optional<IndexPath> indexPathForGlobalIndex(size_t index) const;

    std::optional<size_t> globalIndexForIndexPath(const IndexPath &indexPath) const;

    void insertSection(size_t section, size_t count);

    void deleteSection(size_t section);

    void deleteAllSections();

    void setCount(size_t section, size_t count);

    bool operator==(const SectionRanges &other) const {
        return counts_ == other.counts_;
    }

    private:
    void recomputeLocations();

    std::vector<size_t> counts_;
    std::vector<size_t> starts_;
    size_t total_ = 0;
};

// Every item identifier in one flat order across sections, the section identifiers and the section ranges.
// Identifiers are unique across the whole snapshot.
struct State {
    uint64_t generation = 0;
    OrderedIdentifierSet items;
    OrderedIdentifierSet sections;
    SectionRanges ranges;

    std::optional<IndexPath> indexPathForItem(const Identifier &identifier) const;

    const Identifier *itemForIndexPath(const IndexPath &indexPath) const;

    static uint64_t nextGeneration();
};

struct SnapshotUpdate {
    enum class Action { Insert, Delete, Reload, Move };
    enum class Position { Before, After, Append };

    Action action = Action::Insert;
    bool isSectionOperation = false;
    std::vector<Identifier> identifiers;
    std::optional<Identifier> destination;
    Position position = Position::Append;
    bool destinationIsSection = false;
    bool reconfigure = false;
    bool deleteAll = false;
};

// The storage of a snapshot value, __UIDiffableDataSourceSnapshot: shared state that is copied
// before a mutation when another snapshot still refers to it, plus the log of the snapshot's
// mutations. The log provides the reloaded and reconfigured identifiers and lets a data source
// replay a single mutation without diffing.
class SnapshotStorage {
    public:
    SnapshotStorage();

    explicit SnapshotStorage(std::shared_ptr<const State> state);

    const State &state() const {
        return *state_;
    }

    const std::shared_ptr<const State> &sharedState() const {
        return state_;
    }

    const std::vector<SnapshotUpdate> &pendingUpdates() const {
        return pendingUpdates_;
    }

    void appendItems(std::vector<Identifier> identifiers, const std::optional<Identifier> &section);

    void insertItems(std::vector<Identifier> identifiers, const Identifier &item, bool after);

    void deleteItems(std::vector<Identifier> identifiers);

    void deleteAllItems();

    void moveItem(const Identifier &identifier, const Identifier &item, bool after);

    void reloadItems(std::vector<Identifier> identifiers);

    void reconfigureItems(std::vector<Identifier> identifiers);

    void appendSections(std::vector<Identifier> identifiers);

    void insertSections(std::vector<Identifier> identifiers, const Identifier &section, bool after);

    void deleteSections(std::vector<Identifier> identifiers);

    void moveSection(const Identifier &identifier, const Identifier &section, bool after);

    void reloadSections(std::vector<Identifier> identifiers);

    std::vector<Identifier> itemsInSection(const Identifier &section) const;

    size_t numberOfItemsInSection(const Identifier &section) const;

    std::optional<Identifier> sectionContainingItem(const Identifier &item) const;

    // Identifiers of the logged reloads, in log order without duplicates.
    std::vector<Identifier> loggedReloads(bool sections, bool reconfigured) const;

    bool operator==(const SnapshotStorage &other) const;

    private:
    State &mutableState();

    void commit(SnapshotUpdate update);

    std::shared_ptr<const State> state_;
    std::vector<SnapshotUpdate> pendingUpdates_;
};

// Applies a structural update to a state. `updateItems`, when given, receives the collection view update
// items of the mutation, which is how a data source replays a single mutation without diffing.
void applyUpdate(
    State &state, const SnapshotUpdate &update, std::vector<CollectionViewUpdateItem> *updateItems
);

} // namespace uiui::detail::diffable
