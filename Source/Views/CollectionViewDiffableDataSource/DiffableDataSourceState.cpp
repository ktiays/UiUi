//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionViewDiffableDataSource/Internal/DiffableDataSourceState.h"
#include <algorithm>
#include <atomic>
#include <stdexcept>
#include <string>
#include <unordered_set>

namespace uiui::detail::diffable {
namespace {

using Action = SnapshotUpdate::Action;
using Position = SnapshotUpdate::Position;

const char *kindName(bool sections) {
    return sections ? "section" : "item";
}

void requireUnique(const std::vector<Identifier> &identifiers, bool sections) {
    std::unordered_set<Identifier, IdentifierHash> seen;
    for (const auto &identifier : identifiers) {
        if (!seen.insert(identifier).second) {
            throw std::invalid_argument(
                std::string("Fatal: supplied ") + kindName(sections) + " identifiers are not unique."
            );
        }
    }
}

size_t destinationIndex(size_t from, size_t to, Position position) {
    // The move lands relative to the destination as it is before the source is removed.
    if (from < to) {
        return position == Position::Before ? to - 1 : to;
    }
    return position == Position::After ? to + 1 : to;
}

IndexPath sectionPath(size_t section) {
    return {section, IndexPath::NotFound};
}

} // namespace

std::optional<size_t> OrderedIdentifierSet::indexOf(const Identifier &identifier) const {
    if (!indexesValid_) {
        updateIndexes();
    }
    const auto found = indexes_.find(identifier);
    if (found == indexes_.end()) {
        return std::nullopt;
    }
    return found->second;
}

void OrderedIdentifierSet::updateIndexes() const {
    indexes_.clear();
    indexes_.reserve(values_.size());
    for (size_t index = 0; index < values_.size(); ++index) {
        indexes_.emplace(values_[index], index);
    }
    indexesValid_ = true;
}

void OrderedIdentifierSet::insert(size_t index, const std::vector<Identifier> &identifiers) {
    const bool appending = index == values_.size();
    values_.insert(
        values_.begin() + static_cast<std::ptrdiff_t>(index), identifiers.begin(), identifiers.end()
    );
    if (appending && indexesValid_) {
        for (size_t offset = 0; offset < identifiers.size(); ++offset) {
            indexes_.emplace(identifiers[offset], index + offset);
        }
    } else {
        indexesValid_ = false;
    }
}

void OrderedIdentifierSet::erase(size_t index, size_t count) {
    values_.erase(
        values_.begin() + static_cast<std::ptrdiff_t>(index),
        values_.begin() + static_cast<std::ptrdiff_t>(index + count)
    );
    indexesValid_ = false;
}

void OrderedIdentifierSet::clear() {
    values_.clear();
    indexes_.clear();
    indexesValid_ = true;
}

void OrderedIdentifierSet::move(size_t from, size_t count, size_t to) {
    std::vector<Identifier> block(
        values_.begin() + static_cast<std::ptrdiff_t>(from),
        values_.begin() + static_cast<std::ptrdiff_t>(from + count)
    );
    erase(from, count);
    values_.insert(values_.begin() + static_cast<std::ptrdiff_t>(to), block.begin(), block.end());
    indexesValid_ = false;
}

std::optional<size_t> SectionRanges::sectionForGlobalIndex(size_t index) const {
    if (index >= total_) {
        return std::nullopt;
    }
    const auto found = std::upper_bound(starts_.begin(), starts_.end(), index);
    size_t section = static_cast<size_t>(found - starts_.begin()) - 1;
    // Empty sections share their start with the following section.
    while (counts_[section] == 0 || index >= starts_[section] + counts_[section]) {
        ++section;
    }
    return section;
}

std::optional<IndexPath> SectionRanges::indexPathForGlobalIndex(size_t index) const {
    const auto section = sectionForGlobalIndex(index);
    if (!section) {
        return std::nullopt;
    }
    return IndexPath{*section, index - starts_[*section]};
}

std::optional<size_t> SectionRanges::globalIndexForIndexPath(const IndexPath &indexPath) const {
    if (indexPath.section >= counts_.size() || indexPath.item >= counts_[indexPath.section]) {
        return std::nullopt;
    }
    return starts_[indexPath.section] + indexPath.item;
}

void SectionRanges::insertSection(size_t section, size_t count) {
    counts_.insert(counts_.begin() + static_cast<std::ptrdiff_t>(section), count);
    recomputeLocations();
}

void SectionRanges::deleteSection(size_t section) {
    counts_.erase(counts_.begin() + static_cast<std::ptrdiff_t>(section));
    recomputeLocations();
}

void SectionRanges::deleteAllSections() {
    counts_.clear();
    recomputeLocations();
}

void SectionRanges::setCount(size_t section, size_t count) {
    counts_[section] = count;
    recomputeLocations();
}

void SectionRanges::recomputeLocations() {
    starts_.resize(counts_.size());
    total_ = 0;
    for (size_t section = 0; section < counts_.size(); ++section) {
        starts_[section] = total_;
        total_ += counts_[section];
    }
}

std::optional<IndexPath> State::indexPathForItem(const Identifier &identifier) const {
    const auto index = items.indexOf(identifier);
    if (!index) {
        return std::nullopt;
    }
    return ranges.indexPathForGlobalIndex(*index);
}

const Identifier *State::itemForIndexPath(const IndexPath &indexPath) const {
    const auto index = ranges.globalIndexForIndexPath(indexPath);
    return index ? &items[*index] : nullptr;
}

uint64_t State::nextGeneration() {
    static std::atomic<uint64_t> generation{0};
    return ++generation;
}

namespace {

void insertItems(
    State &state, const SnapshotUpdate &update, std::vector<CollectionViewUpdateItem> *updateItems
) {
    std::vector<Identifier> existing;
    for (const auto &identifier : update.identifiers) {
        if (state.items.contains(identifier)) {
            existing.push_back(identifier);
        }
    }
    if (!existing.empty()) {
        SnapshotUpdate removal;
        removal.action = Action::Delete;
        removal.identifiers = existing;
        applyUpdate(state, removal, updateItems);
    }
    size_t section = 0;
    size_t globalIndex = 0;
    if (update.destinationIsSection || !update.destination) {
        if (state.sections.empty()) {
            throw std::logic_error(
                "There are currently no sections in the data source. Please add a section first."
            );
        }
        if (update.destination) {
            const auto index = state.sections.indexOf(*update.destination);
            if (!index) {
                throw std::logic_error("Destination section identifier does not exist in snapshot");
            }
            section = *index;
        } else {
            section = state.sections.size() - 1;
        }
        const auto range = state.ranges.rangeForSection(section);
        globalIndex = range.location + range.length;
    } else {
        const auto index = state.items.indexOf(*update.destination);
        if (!index) {
            throw std::logic_error("Destination item identifier does not exist in snapshot");
        }
        section = *state.ranges.sectionForGlobalIndex(*index);
        globalIndex = *index + (update.position == Position::After ? 1 : 0);
    }
    state.items.insert(globalIndex, update.identifiers);
    state.ranges.setCount(section, state.ranges.numberOfItemsInSection(section) + update.identifiers.size());
    if (updateItems) {
        for (size_t offset = 0; offset < update.identifiers.size(); ++offset) {
            updateItems->emplace_back(
                std::nullopt,
                state.ranges.indexPathForGlobalIndex(globalIndex + offset),
                CollectionUpdateAction::Insert
            );
        }
    }
}

void insertSections(
    State &state, const SnapshotUpdate &update, std::vector<CollectionViewUpdateItem> *updateItems
) {
    for (const auto &identifier : update.identifiers) {
        if (state.sections.contains(identifier)) {
            throw std::logic_error(
                "Diffable data source detected an attempt to insert or append a section identifier that "
                "already "
                "exists in the snapshot. Identifiers in a snapshot must be unique."
            );
        }
    }
    size_t index = state.sections.size();
    if (update.destination) {
        const auto destination = state.sections.indexOf(*update.destination);
        if (!destination) {
            throw std::logic_error("Destination section identifier does not exist in snapshot");
        }
        index = *destination + (update.position == Position::After ? 1 : 0);
    }
    state.sections.insert(index, update.identifiers);
    for (size_t offset = 0; offset < update.identifiers.size(); ++offset) {
        state.ranges.insertSection(index + offset, 0);
        if (updateItems) {
            updateItems->emplace_back(
                std::nullopt, sectionPath(index + offset), CollectionUpdateAction::Insert
            );
        }
    }
}

void deleteItems(
    State &state, const SnapshotUpdate &update, std::vector<CollectionViewUpdateItem> *updateItems
) {
    std::vector<size_t> indexes;
    for (const auto &identifier : update.identifiers) {
        if (const auto index = state.items.indexOf(identifier)) {
            indexes.push_back(*index);
        }
    }
    std::sort(indexes.begin(), indexes.end());
    if (updateItems) {
        for (const auto index : indexes) {
            updateItems->emplace_back(
                state.ranges.indexPathForGlobalIndex(index), std::nullopt, CollectionUpdateAction::Delete
            );
        }
    }
    for (auto index = indexes.rbegin(); index != indexes.rend(); ++index) {
        const auto section = *state.ranges.sectionForGlobalIndex(*index);
        state.items.erase(*index);
        state.ranges.setCount(section, state.ranges.numberOfItemsInSection(section) - 1);
    }
}

void deleteSections(
    State &state, const SnapshotUpdate &update, std::vector<CollectionViewUpdateItem> *updateItems
) {
    std::vector<size_t> indexes;
    for (const auto &identifier : update.identifiers) {
        if (const auto index = state.sections.indexOf(identifier)) {
            indexes.push_back(*index);
        }
    }
    std::sort(indexes.begin(), indexes.end());
    for (auto index = indexes.rbegin(); index != indexes.rend(); ++index) {
        const auto range = state.ranges.rangeForSection(*index);
        state.items.erase(range.location, range.length);
        state.ranges.deleteSection(*index);
        state.sections.erase(*index);
    }
    if (updateItems) {
        for (const auto index : indexes) {
            updateItems->emplace_back(sectionPath(index), std::nullopt, CollectionUpdateAction::Delete);
        }
    }
}

void moveItem(
    State &state, const SnapshotUpdate &update, std::vector<CollectionViewUpdateItem> *updateItems
) {
    const auto from = state.items.indexOf(update.identifiers.front());
    if (!from) {
        throw std::logic_error("Source item identifier does not exist in snapshot");
    }
    const auto to = state.items.indexOf(*update.destination);
    if (!to) {
        throw std::logic_error("Destination item identifier does not exist in snapshot");
    }
    const auto before = state.ranges.indexPathForGlobalIndex(*from);
    const size_t fromSection = before->section;
    const size_t toSection = *state.ranges.sectionForGlobalIndex(*to);
    const size_t destination = destinationIndex(*from, *to, update.position);
    state.items.move(*from, 1, destination);
    state.ranges.setCount(fromSection, state.ranges.numberOfItemsInSection(fromSection) - 1);
    state.ranges.setCount(toSection, state.ranges.numberOfItemsInSection(toSection) + 1);
    if (updateItems) {
        updateItems->emplace_back(
            before, state.ranges.indexPathForGlobalIndex(destination), CollectionUpdateAction::Move
        );
    }
}

void moveSection(
    State &state, const SnapshotUpdate &update, std::vector<CollectionViewUpdateItem> *updateItems
) {
    const auto from = state.sections.indexOf(update.identifiers.front());
    if (!from) {
        throw std::logic_error("Source section identifier does not exist in snapshot");
    }
    const auto to = state.sections.indexOf(*update.destination);
    if (!to) {
        throw std::logic_error("Destination section identifier does not exist in snapshot");
    }
    const size_t destination = destinationIndex(*from, *to, update.position);
    const auto range = state.ranges.rangeForSection(*from);
    std::vector<Identifier> block(
        state.items.values().begin() + static_cast<std::ptrdiff_t>(range.location),
        state.items.values().begin() + static_cast<std::ptrdiff_t>(range.location + range.length)
    );
    state.items.erase(range.location, range.length);
    state.ranges.deleteSection(*from);
    state.sections.move(*from, 1, destination);
    state.ranges.insertSection(destination, 0);
    state.items.insert(state.ranges.rangeForSection(destination).location, block);
    state.ranges.setCount(destination, block.size());
    if (updateItems) {
        updateItems->emplace_back(sectionPath(*from), sectionPath(destination), CollectionUpdateAction::Move);
    }
}

} // namespace

void applyUpdate(
    State &state, const SnapshotUpdate &update, std::vector<CollectionViewUpdateItem> *updateItems
) {
    switch (update.action) {
        case Action::Insert:
            if (update.isSectionOperation) {
                insertSections(state, update, updateItems);
            } else {
                insertItems(state, update, updateItems);
            }
            break;
        case Action::Delete:
            if (update.deleteAll) {
                if (updateItems) {
                    for (size_t section = 0; section < state.sections.size(); ++section) {
                        updateItems->emplace_back(
                            sectionPath(section), std::nullopt, CollectionUpdateAction::Delete
                        );
                    }
                }
                state.items.clear();
                state.sections.clear();
                state.ranges.deleteAllSections();
            } else if (update.isSectionOperation) {
                deleteSections(state, update, updateItems);
            } else {
                deleteItems(state, update, updateItems);
            }
            break;
        case Action::Move:
            if (update.isSectionOperation) {
                moveSection(state, update, updateItems);
            } else {
                moveItem(state, update, updateItems);
            }
            break;
        case Action::Reload:
            break;
    }
}

SnapshotStorage::SnapshotStorage() : state_(std::make_shared<State>()) {
    std::const_pointer_cast<State>(state_)->generation = State::nextGeneration();
}

SnapshotStorage::SnapshotStorage(std::shared_ptr<const State> state) : state_(std::move(state)) {}

State &SnapshotStorage::mutableState() {
    if (state_.use_count() != 1) {
        state_ = std::make_shared<State>(*state_);
    }
    return *std::const_pointer_cast<State>(state_);
}

void SnapshotStorage::commit(SnapshotUpdate update) {
    // -[__UIDiffableDataSourceSnapshot _commitUpdateAtomic:].
    requireUnique(update.identifiers, update.isSectionOperation);
    if (update.action == Action::Move && update.destination &&
        update.identifiers.front() == *update.destination) {
        throw std::logic_error(
            std::string("Invalid update: destination for ") +
            (update.isSectionOperation ? "section" : "item") + " move is the same as the source."
        );
    }
    if (update.action == Action::Insert && update.destination && !update.destinationIsSection) {
        for (const auto &identifier : update.identifiers) {
            if (identifier == *update.destination) {
                throw std::logic_error(
                    update.isSectionOperation
                        ? "Invalid update: destination for section operation is in the inserted section list."
                        : "Invalid update: destination for insertion operation is in the insertion "
                          "identifier list."
                );
            }
        }
    }
    if (update.action == Action::Reload) {
        const auto &identifiers = update.isSectionOperation ? state_->sections : state_->items;
        for (const auto &identifier : update.identifiers) {
            if (!identifiers.contains(identifier)) {
                throw std::logic_error(
                    std::string("Attempted to ") + (update.reconfigure ? "reconfigure" : "reload") + " " +
                    kindName(update.isSectionOperation) + " identifier that does not exist in the snapshot"
                );
            }
        }
    } else {
        applyUpdate(mutableState(), update, nullptr);
    }
    pendingUpdates_.push_back(std::move(update));
}

void SnapshotStorage::appendItems(
    std::vector<Identifier> identifiers, const std::optional<Identifier> &section
) {
    SnapshotUpdate update;
    update.identifiers = std::move(identifiers);
    update.destination = section;
    update.destinationIsSection = true;
    commit(std::move(update));
}

void SnapshotStorage::insertItems(std::vector<Identifier> identifiers, const Identifier &item, bool after) {
    SnapshotUpdate update;
    update.identifiers = std::move(identifiers);
    update.destination = item;
    update.position = after ? Position::After : Position::Before;
    commit(std::move(update));
}

void SnapshotStorage::deleteItems(std::vector<Identifier> identifiers) {
    SnapshotUpdate update;
    update.action = Action::Delete;
    update.identifiers = std::move(identifiers);
    commit(std::move(update));
}

void SnapshotStorage::deleteAllItems() {
    SnapshotUpdate update;
    update.action = Action::Delete;
    update.deleteAll = true;
    commit(std::move(update));
}

void SnapshotStorage::moveItem(const Identifier &identifier, const Identifier &item, bool after) {
    SnapshotUpdate update;
    update.action = Action::Move;
    update.identifiers = {identifier};
    update.destination = item;
    update.position = after ? Position::After : Position::Before;
    commit(std::move(update));
}

void SnapshotStorage::reloadItems(std::vector<Identifier> identifiers) {
    SnapshotUpdate update;
    update.action = Action::Reload;
    update.identifiers = std::move(identifiers);
    commit(std::move(update));
}

void SnapshotStorage::reconfigureItems(std::vector<Identifier> identifiers) {
    SnapshotUpdate update;
    update.action = Action::Reload;
    update.identifiers = std::move(identifiers);
    update.reconfigure = true;
    commit(std::move(update));
}

void SnapshotStorage::appendSections(std::vector<Identifier> identifiers) {
    SnapshotUpdate update;
    update.isSectionOperation = true;
    update.identifiers = std::move(identifiers);
    commit(std::move(update));
}

void SnapshotStorage::insertSections(
    std::vector<Identifier> identifiers, const Identifier &section, bool after
) {
    SnapshotUpdate update;
    update.isSectionOperation = true;
    update.identifiers = std::move(identifiers);
    update.destination = section;
    update.position = after ? Position::After : Position::Before;
    commit(std::move(update));
}

void SnapshotStorage::deleteSections(std::vector<Identifier> identifiers) {
    SnapshotUpdate update;
    update.action = Action::Delete;
    update.isSectionOperation = true;
    update.identifiers = std::move(identifiers);
    commit(std::move(update));
}

void SnapshotStorage::moveSection(const Identifier &identifier, const Identifier &section, bool after) {
    SnapshotUpdate update;
    update.action = Action::Move;
    update.isSectionOperation = true;
    update.identifiers = {identifier};
    update.destination = section;
    update.position = after ? Position::After : Position::Before;
    commit(std::move(update));
}

void SnapshotStorage::reloadSections(std::vector<Identifier> identifiers) {
    SnapshotUpdate update;
    update.action = Action::Reload;
    update.isSectionOperation = true;
    update.identifiers = std::move(identifiers);
    commit(std::move(update));
}

namespace {

SectionRanges::Range checkedSectionRange(const State &state, const Identifier &section) {
    const auto index = state.sections.indexOf(section);
    if (!index) {
        throw std::logic_error(
            "Section identifier was not found. You can verify the section exists by calling the "
            "indexOfSectionIdentifier API (which has O(1) performance)"
        );
    }
    return state.ranges.rangeForSection(*index);
}

} // namespace

std::vector<Identifier> SnapshotStorage::itemsInSection(const Identifier &section) const {
    const auto range = checkedSectionRange(*state_, section);
    const auto &items = state_->items.values();
    return {
        items.begin() + static_cast<std::ptrdiff_t>(range.location),
        items.begin() + static_cast<std::ptrdiff_t>(range.location + range.length)
    };
}

size_t SnapshotStorage::numberOfItemsInSection(const Identifier &section) const {
    return checkedSectionRange(*state_, section).length;
}

std::optional<Identifier> SnapshotStorage::sectionContainingItem(const Identifier &item) const {
    const auto index = state_->items.indexOf(item);
    if (!index) {
        return std::nullopt;
    }
    return state_->sections[*state_->ranges.sectionForGlobalIndex(*index)];
}

std::vector<Identifier> SnapshotStorage::loggedReloads(bool sections, bool reconfigured) const {
    std::vector<Identifier> result;
    std::unordered_set<Identifier, IdentifierHash> seen;
    for (const auto &update : pendingUpdates_) {
        if (update.action != Action::Reload || update.isSectionOperation != sections ||
            update.reconfigure != reconfigured) {
            continue;
        }
        for (const auto &identifier : update.identifiers) {
            if (seen.insert(identifier).second) {
                result.push_back(identifier);
            }
        }
    }
    return result;
}

bool SnapshotStorage::operator==(const SnapshotStorage &other) const {
    return state_->ranges == other.state_->ranges && state_->sections == other.state_->sections &&
           state_->items == other.state_->items;
}

} // namespace uiui::detail::diffable
