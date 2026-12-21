//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/IndexPath.h"
#include <optional>

namespace uiui {

enum class CollectionUpdateAction { Insert, Delete, Reload, Move, None };

// One change of a batch update as the layout sees it, UICollectionViewUpdateItem. Section changes
// carry IndexPath::NotFound as their item. Inserts have only a final index path, deletes and reloads
// only an initial one, and moves both.
class CollectionViewUpdateItem {
    public:
    CollectionViewUpdateItem(
        std::optional<IndexPath> initialIndexPath,
        std::optional<IndexPath> finalIndexPath,
        CollectionUpdateAction action
    )
        : initialIndexPath_(initialIndexPath), finalIndexPath_(finalIndexPath), action_(action) {}

    const std::optional<IndexPath> &indexPathBeforeUpdate() const {
        return initialIndexPath_;
    }

    const std::optional<IndexPath> &indexPathAfterUpdate() const {
        return finalIndexPath_;
    }

    CollectionUpdateAction updateAction() const {
        return action_;
    }

    bool isSectionOperation() const {
        const auto &indexPath = initialIndexPath_ ? initialIndexPath_ : finalIndexPath_;
        return indexPath && indexPath->item == IndexPath::NotFound;
    }

    // A reload issued by reconfigureItemsAtIndexPaths, which keeps the existing cell.
    bool isReconfigure() const {
        return reconfigure_;
    }

    void setReconfigure(bool reconfigure) {
        reconfigure_ = reconfigure;
    }

    bool operator==(const CollectionViewUpdateItem &) const = default;

    private:
    std::optional<IndexPath> initialIndexPath_;
    std::optional<IndexPath> finalIndexPath_;
    CollectionUpdateAction action_;
    bool reconfigure_ = false;
};

} // namespace uiui
