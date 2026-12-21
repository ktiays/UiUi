//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionReusableView.h"
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace uiui::detail::collectionView {

class SubviewCollection {
    public:
    using ViewMap = std::map<IndexPath, std::shared_ptr<CollectionReusableView>>;

    std::shared_ptr<CollectionReusableView>
    view(CollectionElementCategory category, const std::string &kind, const IndexPath &indexPath) const;

    void setView(
        const std::shared_ptr<CollectionReusableView> &view,
        CollectionElementCategory category,
        const std::string &kind,
        const IndexPath &indexPath
    );

    void removeView(CollectionElementCategory category, const std::string &kind, const IndexPath &indexPath);

    const ViewMap &cells() const {
        return cells_;
    }

    ViewMap supplementariesOfKind(const std::string &kind) const;

    ViewMap decorationsOfKind(const std::string &kind) const;

    bool containsView(const CollectionReusableView *view) const;

    bool empty() const {
        return cells_.empty() && supplementaries_.empty() && decorations_.empty();
    }

    void clear();

    // Cells, then supplementary views by kind, then decoration views by kind.
    void enumerate(
        const std::function<void(
            CollectionElementCategory,
            const std::string &,
            const IndexPath &,
            const std::shared_ptr<CollectionReusableView> &
        )> &body
    ) const;

    std::vector<std::shared_ptr<CollectionReusableView>> allViews() const;

    private:
    ViewMap cells_;
    std::map<std::string, ViewMap> supplementaries_;
    std::map<std::string, ViewMap> decorations_;
};

class SubviewManager {
    public:
    SubviewCollection &visibleViews() {
        return visibleViews_;
    }

    const SubviewCollection &visibleViews() const {
        return visibleViews_;
    }

    // LIFO per element kind and reuse identifier.
    std::shared_ptr<CollectionReusableView>
    dequeueReusableView(const std::string &kind, const std::string &identifier);

    bool enqueueViewForReuse(
        const std::shared_ptr<CollectionReusableView> &view, const std::string &kind, double containerArea
    );

    bool isViewInReuseQueue(const CollectionReusableView *view) const;

    void removeFromReuseQueues(const CollectionReusableView *view);

    // Every queued view, for purging.
    std::vector<std::shared_ptr<CollectionReusableView>> takeAllQueuedViews();

    // Views handed out by a dequeue call that the data source has not returned yet.
    std::set<std::shared_ptr<CollectionReusableView>> &dequeuedViews() {
        return dequeuedViews_;
    }

    // Views created in the current visible-cells pass, which are never animated by it.
    std::set<const CollectionReusableView *> &viewsPreparingForDisplay() {
        return viewsPreparingForDisplay_;
    }

    private:
    SubviewCollection visibleViews_;
    std::map<std::string, std::map<std::string, std::vector<std::shared_ptr<CollectionReusableView>>>>
        reuseQueues_;
    std::set<std::shared_ptr<CollectionReusableView>> dequeuedViews_;
    std::set<const CollectionReusableView *> viewsPreparingForDisplay_;
};

// The element kind cells are filed under in the reuse queues.
inline const std::string CollectionElementKindCell = "CollectionElementKindCell";

} // namespace uiui::detail::collectionView
