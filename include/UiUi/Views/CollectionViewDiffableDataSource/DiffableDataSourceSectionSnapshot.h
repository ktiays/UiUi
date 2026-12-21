//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <unordered_set>
#include <vector>

namespace uiui {

// The items of one section as a tree, NSDiffableDataSourceSectionSnapshot: items in depth-first order
// with their levels and expansion. Applying it to a diffable data source shows its visible items, those
// whose ancestors are all expanded; collapsed descendants are not items of the collection view.
template <class ItemIdentifier> class DiffableDataSourceSectionSnapshot {
    public:
    DiffableDataSourceSectionSnapshot() = default;

    // Appends at the root, or as the last children of `parent`.
    void appendItems(
        const std::vector<ItemIdentifier> &items, const std::optional<ItemIdentifier> &parent = std::nullopt
    ) {
        requireAbsent(items);
        if (!parent) {
            for (const auto &item : items) {
                nodes_.push_back({item, 0, false});
            }
            return;
        }
        const size_t index =
            requireIndex(*parent, "Parent item identifier does not exist in section snapshot");
        const size_t end = subtreeEnd(index);
        std::vector<Node> inserted;
        for (const auto &item : items) {
            inserted.push_back({item, nodes_[index].level + 1, false});
        }
        nodes_.insert(nodes_.begin() + static_cast<std::ptrdiff_t>(end), inserted.begin(), inserted.end());
    }

    // Inserts siblings before or after an item.
    void insertItemsBeforeItem(const std::vector<ItemIdentifier> &items, const ItemIdentifier &beforeItem) {
        requireAbsent(items);
        const size_t index = requireIndex(beforeItem, "Item identifier does not exist in section snapshot");
        insertSiblings(items, index, nodes_[index].level);
    }

    void insertItemsAfterItem(const std::vector<ItemIdentifier> &items, const ItemIdentifier &afterItem) {
        requireAbsent(items);
        const size_t index = requireIndex(afterItem, "Item identifier does not exist in section snapshot");
        insertSiblings(items, subtreeEnd(index), nodes_[index].level);
    }

    // Deletes the items and all their descendants.
    void deleteItems(const std::vector<ItemIdentifier> &items) {
        for (const auto &item : items) {
            if (const auto index = indexOf(item)) {
                nodes_.erase(
                    nodes_.begin() + static_cast<std::ptrdiff_t>(*index),
                    nodes_.begin() + static_cast<std::ptrdiff_t>(subtreeEnd(*index))
                );
            }
        }
    }

    void deleteAll() {
        nodes_.clear();
    }

    // Missing items are ignored.
    void expand(const std::vector<ItemIdentifier> &items) {
        setExpanded(items, true);
    }

    void collapse(const std::vector<ItemIdentifier> &items) {
        setExpanded(items, false);
    }

    bool isExpanded(const ItemIdentifier &item) const {
        return nodes_[requireIndex(item, "Item identifier does not exist in section snapshot")].expanded;
    }

    bool isVisible(const ItemIdentifier &item) const {
        size_t index = requireIndex(item, "Item identifier does not exist in section snapshot");
        while (const auto parent = parentIndex(index)) {
            if (!nodes_[*parent].expanded) {
                return false;
            }
            index = *parent;
        }
        return true;
    }

    size_t levelOfItem(const ItemIdentifier &item) const {
        return nodes_[requireIndex(item, "Item identifier does not exist in section snapshot")].level;
    }

    std::optional<ItemIdentifier> parentOfChildItem(const ItemIdentifier &item) const {
        const auto index = indexOf(item);
        if (!index) {
            return std::nullopt;
        }
        const auto parent = parentIndex(*index);
        return parent ? std::optional<ItemIdentifier>(nodes_[*parent].item) : std::nullopt;
    }

    bool contains(const ItemIdentifier &item) const {
        return indexOf(item).has_value();
    }

    std::optional<size_t> index(const ItemIdentifier &item) const {
        return indexOf(item);
    }

    // Every item in depth-first order.
    std::vector<ItemIdentifier> items() const {
        std::vector<ItemIdentifier> result;
        for (const auto &node : nodes_) {
            result.push_back(node.item);
        }
        return result;
    }

    std::vector<ItemIdentifier> rootItems() const {
        std::vector<ItemIdentifier> result;
        for (const auto &node : nodes_) {
            if (node.level == 0) {
                result.push_back(node.item);
            }
        }
        return result;
    }

    // The items whose ancestors are all expanded, in depth-first order.
    std::vector<ItemIdentifier> visibleItems() const {
        std::vector<ItemIdentifier> result;
        std::optional<size_t> hiddenBelow;
        for (const auto &node : nodes_) {
            if (hiddenBelow && node.level > *hiddenBelow) {
                continue;
            }
            hiddenBelow.reset();
            result.push_back(node.item);
            if (!node.expanded) {
                hiddenBelow = node.level;
            }
        }
        return result;
    }

    // The subtree of `parent`, rooted at the parent or at its children.
    DiffableDataSourceSectionSnapshot
    snapshotOfParentItem(const ItemIdentifier &parent, bool includingParent = false) const {
        const size_t index =
            requireIndex(parent, "Parent item identifier does not exist in section snapshot");
        DiffableDataSourceSectionSnapshot result;
        const size_t base = nodes_[index].level + (includingParent ? 0 : 1);
        for (size_t position = includingParent ? index : index + 1; position < subtreeEnd(index);
             ++position) {
            auto node = nodes_[position];
            node.level -= base;
            result.nodes_.push_back(node);
        }
        return result;
    }

    // Replaces the children of `parent` with the items of another section snapshot.
    void replaceChildrenOfParentItem(
        const ItemIdentifier &parent, const DiffableDataSourceSectionSnapshot &snapshot
    ) {
        const size_t index =
            requireIndex(parent, "Parent item identifier does not exist in section snapshot");
        nodes_.erase(
            nodes_.begin() + static_cast<std::ptrdiff_t>(index + 1),
            nodes_.begin() + static_cast<std::ptrdiff_t>(subtreeEnd(index))
        );
        requireAbsent(snapshot.items());
        std::vector<Node> inserted;
        for (auto node : snapshot.nodes_) {
            node.level += nodes_[index].level + 1;
            inserted.push_back(node);
        }
        nodes_.insert(
            nodes_.begin() + static_cast<std::ptrdiff_t>(index + 1), inserted.begin(), inserted.end()
        );
    }

    private:
    struct Node {
        ItemIdentifier item;
        size_t level = 0;
        bool expanded = false;
    };

    std::optional<size_t> indexOf(const ItemIdentifier &item) const {
        for (size_t index = 0; index < nodes_.size(); ++index) {
            if (nodes_[index].item == item) {
                return index;
            }
        }
        return std::nullopt;
    }

    size_t requireIndex(const ItemIdentifier &item, const char *message) const {
        const auto index = indexOf(item);
        if (!index) {
            throw std::logic_error(message);
        }
        return *index;
    }

    void requireAbsent(const std::vector<ItemIdentifier> &items) const {
        for (size_t index = 0; index < items.size(); ++index) {
            const bool duplicate =
                contains(items[index]) ||
                std::find(items.begin(), items.begin() + static_cast<std::ptrdiff_t>(index), items[index]) !=
                    items.begin() + static_cast<std::ptrdiff_t>(index);
            if (duplicate) {
                throw std::logic_error("Identifiers in a section snapshot must be unique.");
            }
        }
    }

    size_t subtreeEnd(size_t index) const {
        size_t end = index + 1;
        while (end < nodes_.size() && nodes_[end].level > nodes_[index].level) {
            ++end;
        }
        return end;
    }

    std::optional<size_t> parentIndex(size_t index) const {
        const size_t level = nodes_[index].level;
        if (level == 0) {
            return std::nullopt;
        }
        for (size_t position = index; position-- > 0;) {
            if (nodes_[position].level == level - 1) {
                return position;
            }
        }
        return std::nullopt;
    }

    void insertSiblings(const std::vector<ItemIdentifier> &items, size_t position, size_t level) {
        std::vector<Node> inserted;
        for (const auto &item : items) {
            inserted.push_back({item, level, false});
        }
        nodes_.insert(
            nodes_.begin() + static_cast<std::ptrdiff_t>(position), inserted.begin(), inserted.end()
        );
    }

    void setExpanded(const std::vector<ItemIdentifier> &items, bool expanded) {
        for (const auto &item : items) {
            if (const auto index = indexOf(item)) {
                nodes_[*index].expanded = expanded;
            }
        }
    }

    std::vector<Node> nodes_;
};

} // namespace uiui
