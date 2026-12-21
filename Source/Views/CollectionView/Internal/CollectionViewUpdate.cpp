//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionView/Internal/CollectionViewUpdate.h"
#include <algorithm>
#include <sstream>

namespace uiui::detail::collectionView {
namespace {

bool isSectionItem(const IndexPath &indexPath) {
    return indexPath.item == IndexPath::NotFound;
}

const char *actionName(CollectionUpdateAction action) {
    switch (action) {
        case CollectionUpdateAction::Insert:
            return "insert";
        case CollectionUpdateAction::Delete:
            return "delete";
        case CollectionUpdateAction::Move:
            return "move";
        case CollectionUpdateAction::Reload:
            return "reload";
        case CollectionUpdateAction::None:
            break;
    }
    return "none";
}

std::string describeCounts(CollectionViewData &model) {
    std::ostringstream stream;
    const size_t sections = model.numberOfSections();
    stream << "{ " << sections << " sections with item counts: [";
    for (size_t section = 0; section < sections; ++section) {
        stream << (section ? ", " : "") << model.numberOfItemsInSection(section);
    }
    stream << "] }";
    return stream.str();
}

} // namespace

IndexPath actionIndexPath(const CollectionViewUpdateItem &item) {
    if (item.updateAction() == CollectionUpdateAction::Insert) {
        return item.indexPathAfterUpdate().value_or(IndexPath{});
    }
    return item.indexPathBeforeUpdate().value_or(IndexPath{});
}

bool compareIndexPaths(const CollectionViewUpdateItem &a, const CollectionViewUpdateItem &b) {
    const auto left = actionIndexPath(a);
    const auto right = actionIndexPath(b);
    if (left.section != right.section) {
        return left.section < right.section;
    }
    return left.item < right.item;
}

bool compareIndexPathsForMoves(const CollectionViewUpdateItem &a, const CollectionViewUpdateItem &b) {
    const bool leftSection = a.isSectionOperation();
    const bool rightSection = b.isSectionOperation();
    if (leftSection != rightSection) {
        return leftSection;
    }
    return compareIndexPaths(a, b);
}

CollectionViewUpdate::CollectionViewUpdate(
    std::vector<CollectionViewUpdateItem> updateItems,
    std::unique_ptr<CollectionViewData> oldModel,
    CollectionViewData &newModel
)
    : updateItems_(std::move(updateItems)), oldModel_(std::move(oldModel)), newModel_(&newModel) {
    for (const auto &item : updateItems_) {
        if (item.updateAction() == CollectionUpdateAction::Move) {
            moveSources_.insert(*item.indexPathBeforeUpdate());
            moveDestinations_.insert(*item.indexPathAfterUpdate());
        }
    }
    generateUpdateMaps();
}

void CollectionViewUpdate::generateUpdateMaps() {
    // Section maps first, then global item maps.
    auto &oldModel = *oldModel_;
    auto &newModel = *newModel_;
    const size_t oldSections = oldModel.numberOfSections();
    const size_t newSections = newModel.numberOfSections();
    const size_t oldItems = oldModel.numberOfItems();
    const size_t newItems = newModel.numberOfItems();
    const auto fail = [&](const std::string &message) {
        if (error_.empty()) {
            error_ = "Invalid batch updates detected: " + message;
        }
    };

    std::map<size_t, size_t> sectionMoves;
    std::vector<std::optional<size_t>> movedItemDestination(oldItems);
    std::vector<bool> oldItemRemoved(oldItems, false);
    std::vector<bool> newItemReserved(newItems, false);
    for (const auto &item : updateItems_) {
        const auto action = item.updateAction();
        const auto before = item.indexPathBeforeUpdate();
        const auto after = item.indexPathAfterUpdate();
        const std::string name = actionName(action);
        if (item.isSectionOperation()) {
            if (before && before->section >= oldSections) {
                fail(
                    "attempt to " + name + " section " + std::to_string(before->section) +
                    ", but there are only " + std::to_string(oldSections) + " sections."
                );
                continue;
            }
            if (after && after->section >= newSections) {
                fail(
                    "attempt to " + name + " to destination section " + std::to_string(after->section) +
                    ", but there are only " + std::to_string(newSections) + " sections."
                );
                continue;
            }
            if (action == CollectionUpdateAction::Delete) {
                deletedSections_.insert(before->section);
            } else if (action == CollectionUpdateAction::Insert) {
                insertedSections_.insert(after->section);
            } else if (action == CollectionUpdateAction::Move) {
                sectionMoves[before->section] = after->section;
            }
            continue;
        }
        std::optional<size_t> oldGlobal;
        std::optional<size_t> newGlobal;
        if (before) {
            if (before->section >= oldSections) {
                fail(
                    "attempt to " + name + " item at index path (" + std::to_string(before->section) + " - " +
                    std::to_string(before->item) + "), but there are only " + std::to_string(oldSections) +
                    " sections."
                );
                continue;
            }
            oldGlobal = oldModel.globalIndexForItemAtIndexPath(*before);
            if (!oldGlobal) {
                fail(
                    "attempt to " + name + " item at index path (" + std::to_string(before->section) + " - " +
                    std::to_string(before->item) + "), but there are only " +
                    std::to_string(oldModel.numberOfItemsInSection(before->section)) +
                    " items in the section."
                );
                continue;
            }
        }
        if (after) {
            if (after->section >= newSections) {
                fail(
                    "attempt to " + name + " item to destination index path (" +
                    std::to_string(after->section) + " - " + std::to_string(after->item) +
                    "), but there are only " + std::to_string(newSections) + " sections."
                );
                continue;
            }
            newGlobal = newModel.globalIndexForItemAtIndexPath(*after);
            if (!newGlobal) {
                fail(
                    "attempt to " + name + " item to destination index path (" +
                    std::to_string(after->section) + " - " + std::to_string(after->item) +
                    "), but there are only " +
                    std::to_string(newModel.numberOfItemsInSection(after->section)) + " items in the section."
                );
                continue;
            }
        }
        if (oldGlobal) {
            oldItemRemoved[*oldGlobal] = true;
        }
        if (newGlobal) {
            newItemReserved[*newGlobal] = true;
        }
        if (oldGlobal && newGlobal) {
            movedItemDestination[*oldGlobal] = newGlobal;
        }
    }
    if (!error_.empty()) {
        return;
    }

    // Sections: survivors keep their order on the slots that are neither inserted nor move targets.
    oldToNewSection_.assign(oldSections, std::nullopt);
    newToOldSection_.assign(newSections, std::nullopt);
    std::vector<bool> newSectionReserved(newSections, false);
    for (const auto section : insertedSections_) {
        newSectionReserved[section] = true;
    }
    for (const auto &[source, destination] : sectionMoves) {
        newSectionReserved[destination] = true;
        oldToNewSection_[source] = destination;
    }
    size_t freeSection = 0;
    for (size_t section = 0; section < oldSections; ++section) {
        if (deletedSections_.count(section) || sectionMoves.count(section)) {
            continue;
        }
        while (freeSection < newSections && newSectionReserved[freeSection]) {
            ++freeSection;
        }
        if (freeSection >= newSections) {
            fail(
                "the number of sections and/or items returned by the data source before and after performing "
                "the "
                "batch updates are inconsistent with the updates."
            );
            break;
        }
        oldToNewSection_[section] = freeSection++;
    }
    for (size_t section = 0; section < oldSections; ++section) {
        if (const auto destination = oldToNewSection_[section]) {
            newToOldSection_[*destination] = section;
        }
    }

    // Items of deleted sections leave; items of inserted sections arrive.
    for (const auto section : deletedSections_) {
        const size_t start = oldModel.numberOfItemsBeforeSection(section);
        for (size_t offset = 0; offset < oldModel.numberOfItemsInSection(section); ++offset) {
            oldItemRemoved[start + offset] = true;
            movedItemDestination[start + offset].reset();
        }
    }
    for (const auto section : insertedSections_) {
        const size_t start = newModel.numberOfItemsBeforeSection(section);
        for (size_t offset = 0; offset < newModel.numberOfItemsInSection(section); ++offset) {
            newItemReserved[start + offset] = true;
        }
    }
    oldToNewItem_.assign(oldItems, std::nullopt);
    newToOldItem_.assign(newItems, std::nullopt);
    for (size_t index = 0; index < oldItems; ++index) {
        if (movedItemDestination[index]) {
            oldToNewItem_[index] = movedItemDestination[index];
        }
    }
    // Moved sections carry their remaining items onto the free slots of their destination.
    std::vector<bool> oldItemPlaced(oldItems, false);
    for (const auto &[source, destination] : sectionMoves) {
        const size_t oldStart = oldModel.numberOfItemsBeforeSection(source);
        const size_t oldCount = oldModel.numberOfItemsInSection(source);
        const size_t newStart = newModel.numberOfItemsBeforeSection(destination);
        const size_t newCount = newModel.numberOfItemsInSection(destination);
        size_t slot = 0;
        for (size_t offset = 0; offset < oldCount; ++offset) {
            const size_t index = oldStart + offset;
            oldItemPlaced[index] = true;
            if (oldItemRemoved[index]) {
                continue;
            }
            while (slot < newCount && newItemReserved[newStart + slot]) {
                ++slot;
            }
            if (slot >= newCount) {
                fail(
                    "the number of sections and/or items returned by the data source before and after "
                    "performing the "
                    "batch updates are inconsistent with the updates."
                );
                break;
            }
            oldToNewItem_[index] = newStart + slot;
            newItemReserved[newStart + slot] = true;
            ++slot;
        }
        for (size_t offset = 0; offset < newCount; ++offset) {
            newItemReserved[newStart + offset] = true;
        }
    }
    // Remaining survivors keep their global order.
    size_t freeItem = 0;
    for (size_t index = 0; index < oldItems && error_.empty(); ++index) {
        if (oldItemRemoved[index] || oldItemPlaced[index]) {
            continue;
        }
        while (freeItem < newItems && newItemReserved[freeItem]) {
            ++freeItem;
        }
        if (freeItem >= newItems) {
            fail(
                "the number of sections and/or items returned by the data source before and after performing "
                "the "
                "batch updates are inconsistent with the updates."
            );
            break;
        }
        oldToNewItem_[index] = freeItem++;
    }
    for (size_t index = 0; index < oldItems; ++index) {
        if (const auto destination = oldToNewItem_[index]) {
            if (*destination >= newItems) {
                fail(
                    "the number of sections and/or items returned by the data source before and after "
                    "performing the "
                    "batch updates are inconsistent with the updates."
                );
                break;
            }
            newToOldItem_[*destination] = index;
        }
    }
    if (!error_.empty()) {
        std::ostringstream stream;
        stream << error_ << "\nData source before updates = " << describeCounts(oldModel)
               << "\nData source after updates = " << describeCounts(newModel) << "\nUpdates = [\n";
        for (const auto &item : updateItems_) {
            const auto indexPath = actionIndexPath(item);
            stream << "\t" << actionName(item.updateAction()) << " ";
            if (item.isSectionOperation()) {
                stream << "section " << indexPath.section;
            } else {
                stream << "item (" << indexPath.section << " - " << indexPath.item << ")";
            }
            if (item.updateAction() == CollectionUpdateAction::Move) {
                const auto &after = *item.indexPathAfterUpdate();
                stream << " to "
                       << (item.isSectionOperation() ? std::to_string(after.section)
                                                     : "(" + std::to_string(after.section) + " - " +
                                                           std::to_string(after.item) + ")");
            }
            stream << ",\n";
        }
        stream << "]";
        error_ = stream.str();
    }
}

std::optional<size_t> CollectionViewUpdate::finalSectionIndexForInitialSectionIndex(size_t section) const {
    return section < oldToNewSection_.size() ? oldToNewSection_[section] : std::nullopt;
}

std::optional<size_t> CollectionViewUpdate::initialSectionIndexForFinalSectionIndex(size_t section) const {
    return section < newToOldSection_.size() ? newToOldSection_[section] : std::nullopt;
}

std::optional<size_t> CollectionViewUpdate::finalGlobalIndexForInitialGlobalIndex(size_t index) const {
    return index < oldToNewItem_.size() ? oldToNewItem_[index] : std::nullopt;
}

std::optional<size_t> CollectionViewUpdate::initialGlobalIndexForFinalGlobalIndex(size_t index) const {
    return index < newToOldItem_.size() ? newToOldItem_[index] : std::nullopt;
}

std::optional<IndexPath>
CollectionViewUpdate::finalIndexPathForInitialIndexPath(const IndexPath &indexPath) const {
    if (isSectionItem(indexPath)) {
        const auto section = finalSectionIndexForInitialSectionIndex(indexPath.section);
        return section ? std::optional<IndexPath>(IndexPath{*section, IndexPath::NotFound}) : std::nullopt;
    }
    const auto global = oldModel_->globalIndexForItemAtIndexPath(indexPath);
    if (!global) {
        return std::nullopt;
    }
    const auto destination = finalGlobalIndexForInitialGlobalIndex(*global);
    return destination ? newModel_->indexPathForItemAtGlobalIndex(*destination) : std::nullopt;
}

std::optional<IndexPath>
CollectionViewUpdate::initialIndexPathForFinalIndexPath(const IndexPath &indexPath) const {
    if (isSectionItem(indexPath)) {
        const auto section = initialSectionIndexForFinalSectionIndex(indexPath.section);
        return section ? std::optional<IndexPath>(IndexPath{*section, IndexPath::NotFound}) : std::nullopt;
    }
    const auto global = newModel_->globalIndexForItemAtIndexPath(indexPath);
    if (!global) {
        return std::nullopt;
    }
    const auto source = initialGlobalIndexForFinalGlobalIndex(*global);
    return source ? oldModel_->indexPathForItemAtGlobalIndex(*source) : std::nullopt;
}

void CollectionViewUpdate::computeAuxiliaryUpdates(CollectionViewLayout &layout) {
    std::set<std::string> supplementaryKinds = oldModel_->knownSupplementaryElementKinds();
    const auto newSupplementaryKinds = newModel_->knownSupplementaryElementKinds();
    supplementaryKinds.insert(newSupplementaryKinds.begin(), newSupplementaryKinds.end());
    std::set<std::string> decorationKinds = oldModel_->knownDecorationElementKinds();
    const auto newDecorationKinds = newModel_->knownDecorationElementKinds();
    decorationKinds.insert(newDecorationKinds.begin(), newDecorationKinds.end());
    for (const auto &kind : supplementaryKinds) {
        for (const auto &indexPath : layout.indexPathsToDeleteForSupplementaryViewOfKind(kind)) {
            deletedAuxiliaries_[kind].insert(indexPath);
        }
        for (const auto &indexPath : layout.indexPathsToInsertForSupplementaryViewOfKind(kind)) {
            insertedAuxiliaries_[kind].insert(indexPath);
        }
    }
    for (const auto &kind : decorationKinds) {
        for (const auto &indexPath : layout.indexPathsToDeleteForDecorationViewOfKind(kind)) {
            deletedAuxiliaries_[kind].insert(indexPath);
        }
        for (const auto &indexPath : layout.indexPathsToInsertForDecorationViewOfKind(kind)) {
            insertedAuxiliaries_[kind].insert(indexPath);
        }
    }
    auxiliaryUpdatesComputed_ = true;
}

bool CollectionViewUpdate::hasDeletedAuxiliaryElementOfKind(
    const std::string &kind, const IndexPath &indexPath
) const {
    const auto found = deletedAuxiliaries_.find(kind);
    return found != deletedAuxiliaries_.end() && found->second.count(indexPath);
}

bool CollectionViewUpdate::hasInsertedAuxiliaryElementOfKind(
    const std::string &kind, const IndexPath &indexPath
) const {
    const auto found = insertedAuxiliaries_.find(kind);
    return found != insertedAuxiliaries_.end() && found->second.count(indexPath);
}

std::optional<IndexPath> CollectionViewUpdate::finalIndexPathForSupplementaryElementOfKind(
    const std::string &kind, const IndexPath &indexPath
) const {
    if (isSectionItem(indexPath)) {
        return indexPath;
    }
    if (hasDeletedAuxiliaryElementOfKind(kind, indexPath)) {
        return std::nullopt;
    }
    const auto section = finalSectionIndexForInitialSectionIndex(indexPath.section);
    if (!section) {
        return std::nullopt;
    }
    if (newModel_->layout()->supplementaryElementKindFollowsItems(kind)) {
        return finalIndexPathForInitialIndexPath(indexPath);
    }
    size_t item = indexPath.item;
    if (const auto deleted = deletedAuxiliaries_.find(kind); deleted != deletedAuxiliaries_.end()) {
        for (const auto &path : deleted->second) {
            if (path.section == indexPath.section && path.item < indexPath.item) {
                --item;
            }
        }
    }
    if (const auto inserted = insertedAuxiliaries_.find(kind); inserted != insertedAuxiliaries_.end()) {
        for (const auto &path : inserted->second) {
            if (path.section == *section && path.item <= item) {
                ++item;
            }
        }
    }
    return IndexPath{*section, item};
}

std::optional<IndexPath> CollectionViewUpdate::initialIndexPathForSupplementaryElementOfKind(
    const std::string &kind, const IndexPath &indexPath
) const {
    if (isSectionItem(indexPath)) {
        return indexPath;
    }
    if (hasInsertedAuxiliaryElementOfKind(kind, indexPath)) {
        return std::nullopt;
    }
    const auto section = initialSectionIndexForFinalSectionIndex(indexPath.section);
    if (!section) {
        return std::nullopt;
    }
    if (newModel_->layout()->supplementaryElementKindFollowsItems(kind)) {
        return initialIndexPathForFinalIndexPath(indexPath);
    }
    size_t item = indexPath.item;
    if (const auto inserted = insertedAuxiliaries_.find(kind); inserted != insertedAuxiliaries_.end()) {
        for (const auto &path : inserted->second) {
            if (path.section == indexPath.section && path.item < indexPath.item) {
                --item;
            }
        }
    }
    if (const auto deleted = deletedAuxiliaries_.find(kind); deleted != deletedAuxiliaries_.end()) {
        for (const auto &path : deleted->second) {
            if (path.section == *section && path.item <= item) {
                ++item;
            }
        }
    }
    return IndexPath{*section, item};
}

} // namespace uiui::detail::collectionView
