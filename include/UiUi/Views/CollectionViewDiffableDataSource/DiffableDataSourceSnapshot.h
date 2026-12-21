//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionViewDiffableDataSource/Internal/DiffableDataSourceState.h"
#include <optional>
#include <vector>

namespace uiui {

template <class SectionIdentifier, class ItemIdentifier> class CollectionViewDiffableDataSource;

// The sections and items a diffable data source displays, NSDiffableDataSourceSnapshot. A value:
// copies share storage until one of them changes. Identifiers are unique across the whole snapshot
// and must be equality comparable and hashable with std::hash.
//
// Inserting an item that already exists moves it into place. Duplicate sections, missing
// destinations and moving an identifier relative to itself throw std::logic_error.
template <class SectionIdentifier, class ItemIdentifier> class DiffableDataSourceSnapshot {
    public:
    DiffableDataSourceSnapshot() = default;

    size_t numberOfItems() const {
        return storage_.state().items.size();
    }

    size_t numberOfSections() const {
        return storage_.state().sections.size();
    }

    std::vector<SectionIdentifier> sectionIdentifiers() const {
        return values<SectionIdentifier>(storage_.state().sections.values());
    }

    std::vector<ItemIdentifier> itemIdentifiers() const {
        return values<ItemIdentifier>(storage_.state().items.values());
    }

    size_t numberOfItemsInSection(const SectionIdentifier &section) const {
        return storage_.numberOfItemsInSection(wrap(section));
    }

    std::vector<ItemIdentifier> itemIdentifiersInSection(const SectionIdentifier &section) const {
        return values<ItemIdentifier>(storage_.itemsInSection(wrap(section)));
    }

    std::optional<SectionIdentifier> sectionIdentifierContainingItem(const ItemIdentifier &item) const {
        const auto section = storage_.sectionContainingItem(wrap(item));
        return section ? std::optional<SectionIdentifier>(section->template value<SectionIdentifier>())
                       : std::nullopt;
    }

    std::optional<size_t> indexOfItem(const ItemIdentifier &item) const {
        return storage_.state().items.indexOf(wrap(item));
    }

    std::optional<size_t> indexOfSection(const SectionIdentifier &section) const {
        return storage_.state().sections.indexOf(wrap(section));
    }

    // Appends to `section`, or to the last section.
    void appendItems(
        const std::vector<ItemIdentifier> &items,
        const std::optional<SectionIdentifier> &section = std::nullopt
    ) {
        storage_.appendItems(
            wrap(items), section ? std::optional<detail::diffable::Identifier>(wrap(*section)) : std::nullopt
        );
    }

    void insertItemsBeforeItem(const std::vector<ItemIdentifier> &items, const ItemIdentifier &beforeItem) {
        storage_.insertItems(wrap(items), wrap(beforeItem), false);
    }

    void insertItemsAfterItem(const std::vector<ItemIdentifier> &items, const ItemIdentifier &afterItem) {
        storage_.insertItems(wrap(items), wrap(afterItem), true);
    }

    // Identifiers that are not in the snapshot are ignored.
    void deleteItems(const std::vector<ItemIdentifier> &items) {
        storage_.deleteItems(wrap(items));
    }

    // Deletes every item and every section.
    void deleteAllItems() {
        storage_.deleteAllItems();
    }

    void moveItemBeforeItem(const ItemIdentifier &item, const ItemIdentifier &beforeItem) {
        storage_.moveItem(wrap(item), wrap(beforeItem), false);
    }

    void moveItemAfterItem(const ItemIdentifier &item, const ItemIdentifier &afterItem) {
        storage_.moveItem(wrap(item), wrap(afterItem), true);
    }

    // Replaces the cells of the items when the snapshot is applied.
    void reloadItems(const std::vector<ItemIdentifier> &items) {
        storage_.reloadItems(wrap(items));
    }

    // Asks the data source to configure the existing cells of the items again.
    void reconfigureItems(const std::vector<ItemIdentifier> &items) {
        storage_.reconfigureItems(wrap(items));
    }

    void appendSections(const std::vector<SectionIdentifier> &sections) {
        storage_.appendSections(wrap(sections));
    }

    void insertSectionsBeforeSection(
        const std::vector<SectionIdentifier> &sections, const SectionIdentifier &beforeSection
    ) {
        storage_.insertSections(wrap(sections), wrap(beforeSection), false);
    }

    void insertSectionsAfterSection(
        const std::vector<SectionIdentifier> &sections, const SectionIdentifier &afterSection
    ) {
        storage_.insertSections(wrap(sections), wrap(afterSection), true);
    }

    // Deletes the sections and their items.
    void deleteSections(const std::vector<SectionIdentifier> &sections) {
        storage_.deleteSections(wrap(sections));
    }

    void moveSectionBeforeSection(const SectionIdentifier &section, const SectionIdentifier &beforeSection) {
        storage_.moveSection(wrap(section), wrap(beforeSection), false);
    }

    void moveSectionAfterSection(const SectionIdentifier &section, const SectionIdentifier &afterSection) {
        storage_.moveSection(wrap(section), wrap(afterSection), true);
    }

    void reloadSections(const std::vector<SectionIdentifier> &sections) {
        storage_.reloadSections(wrap(sections));
    }

    std::vector<ItemIdentifier> reloadedItemIdentifiers() const {
        return values<ItemIdentifier>(storage_.loggedReloads(false, false));
    }

    std::vector<ItemIdentifier> reconfiguredItemIdentifiers() const {
        return values<ItemIdentifier>(storage_.loggedReloads(false, true));
    }

    std::vector<SectionIdentifier> reloadedSectionIdentifiers() const {
        return values<SectionIdentifier>(storage_.loggedReloads(true, false));
    }

    // Equal sections, items and section counts; the logged reloads are ignored.
    bool operator==(const DiffableDataSourceSnapshot &other) const {
        return storage_ == other.storage_;
    }

    private:
    friend class CollectionViewDiffableDataSource<SectionIdentifier, ItemIdentifier>;

    explicit DiffableDataSourceSnapshot(detail::diffable::SnapshotStorage storage)
        : storage_(std::move(storage)) {}

    template <class Value> static detail::diffable::Identifier wrap(const Value &value) {
        return detail::diffable::Identifier::make(value);
    }

    template <class Value>
    static std::vector<detail::diffable::Identifier> wrap(const std::vector<Value> &values) {
        std::vector<detail::diffable::Identifier> identifiers;
        identifiers.reserve(values.size());
        for (const auto &value : values) {
            identifiers.push_back(detail::diffable::Identifier::make(value));
        }
        return identifiers;
    }

    template <class Value>
    static std::vector<Value> values(const std::vector<detail::diffable::Identifier> &identifiers) {
        std::vector<Value> result;
        result.reserve(identifiers.size());
        for (const auto &identifier : identifiers) {
            result.push_back(identifier.template value<Value>());
        }
        return result;
    }

    detail::diffable::SnapshotStorage storage_;
};

} // namespace uiui
