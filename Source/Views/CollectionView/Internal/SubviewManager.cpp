//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionView/Internal/SubviewManager.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::collectionView {

std::shared_ptr<CollectionReusableView> SubviewCollection::view(
    CollectionElementCategory category, const std::string &kind, const IndexPath &indexPath
) const {
    const ViewMap *map = nullptr;
    switch (category) {
        case CollectionElementCategory::Cell:
            map = &cells_;
            break;
        case CollectionElementCategory::SupplementaryView: {
            const auto found = supplementaries_.find(kind);
            map = found == supplementaries_.end() ? nullptr : &found->second;
            break;
        }
        case CollectionElementCategory::DecorationView: {
            const auto found = decorations_.find(kind);
            map = found == decorations_.end() ? nullptr : &found->second;
            break;
        }
    }
    if (!map) {
        return nullptr;
    }
    const auto found = map->find(indexPath);
    return found == map->end() ? nullptr : found->second;
}

void SubviewCollection::setView(
    const std::shared_ptr<CollectionReusableView> &view,
    CollectionElementCategory category,
    const std::string &kind,
    const IndexPath &indexPath
) {
    switch (category) {
        case CollectionElementCategory::Cell:
            cells_[indexPath] = view;
            break;
        case CollectionElementCategory::SupplementaryView:
            supplementaries_[kind][indexPath] = view;
            break;
        case CollectionElementCategory::DecorationView:
            decorations_[kind][indexPath] = view;
            break;
    }
}

void SubviewCollection::removeView(
    CollectionElementCategory category, const std::string &kind, const IndexPath &indexPath
) {
    switch (category) {
        case CollectionElementCategory::Cell:
            cells_.erase(indexPath);
            break;
        case CollectionElementCategory::SupplementaryView: {
            const auto found = supplementaries_.find(kind);
            if (found != supplementaries_.end()) {
                found->second.erase(indexPath);
                if (found->second.empty()) {
                    supplementaries_.erase(found);
                }
            }
            break;
        }
        case CollectionElementCategory::DecorationView: {
            const auto found = decorations_.find(kind);
            if (found != decorations_.end()) {
                found->second.erase(indexPath);
                if (found->second.empty()) {
                    decorations_.erase(found);
                }
            }
            break;
        }
    }
}

SubviewCollection::ViewMap SubviewCollection::supplementariesOfKind(const std::string &kind) const {
    const auto found = supplementaries_.find(kind);
    return found == supplementaries_.end() ? ViewMap{} : found->second;
}

SubviewCollection::ViewMap SubviewCollection::decorationsOfKind(const std::string &kind) const {
    const auto found = decorations_.find(kind);
    return found == decorations_.end() ? ViewMap{} : found->second;
}

bool SubviewCollection::containsView(const CollectionReusableView *view) const {
    bool found = false;
    enumerate([&](CollectionElementCategory, const std::string &, const IndexPath &, const auto &candidate) {
        found = found || candidate.get() == view;
    });
    return found;
}

void SubviewCollection::clear() {
    cells_.clear();
    supplementaries_.clear();
    decorations_.clear();
}

void SubviewCollection::enumerate(
    const std::function<void(
        CollectionElementCategory,
        const std::string &,
        const IndexPath &,
        const std::shared_ptr<CollectionReusableView> &
    )> &body
) const {
    static const std::string noKind;
    for (const auto &[indexPath, view] : cells_) {
        body(CollectionElementCategory::Cell, noKind, indexPath, view);
    }
    for (const auto &[kind, views] : supplementaries_) {
        for (const auto &[indexPath, view] : views) {
            body(CollectionElementCategory::SupplementaryView, kind, indexPath, view);
        }
    }
    for (const auto &[kind, views] : decorations_) {
        for (const auto &[indexPath, view] : views) {
            body(CollectionElementCategory::DecorationView, kind, indexPath, view);
        }
    }
}

std::vector<std::shared_ptr<CollectionReusableView>> SubviewCollection::allViews() const {
    std::vector<std::shared_ptr<CollectionReusableView>> views;
    enumerate([&](CollectionElementCategory, const std::string &, const IndexPath &, const auto &view) {
        views.push_back(view);
    });
    return views;
}

std::shared_ptr<CollectionReusableView>
SubviewManager::dequeueReusableView(const std::string &kind, const std::string &identifier) {
    const auto kindQueues = reuseQueues_.find(kind);
    if (kindQueues == reuseQueues_.end()) {
        return nullptr;
    }
    const auto queue = kindQueues->second.find(identifier);
    if (queue == kindQueues->second.end() || queue->second.empty()) {
        return nullptr;
    }
    auto view = queue->second.back();
    queue->second.pop_back();
    if (queue->second.empty()) {
        kindQueues->second.erase(queue);
    }
    return view;
}

bool SubviewManager::enqueueViewForReuse(
    const std::shared_ptr<CollectionReusableView> &view, const std::string &kind, double containerArea
) {
    auto &queue = reuseQueues_[kind][view->reuseIdentifier()];
    const auto size = view->bounds().size;
    const double viewArea = std::max(1.0, size.width * size.height);
    const size_t capacity = static_cast<size_t>(std::ceil(containerArea * 1.5 / viewArea)) + 1;
    if (queue.size() >= capacity) {
        return false;
    }
    if (std::find(queue.begin(), queue.end(), view) == queue.end()) {
        queue.push_back(view);
    }
    return true;
}

bool SubviewManager::isViewInReuseQueue(const CollectionReusableView *view) const {
    for (const auto &[kind, queues] : reuseQueues_) {
        for (const auto &[identifier, queue] : queues) {
            for (const auto &queued : queue) {
                if (queued.get() == view) {
                    return true;
                }
            }
        }
    }
    return false;
}

void SubviewManager::removeFromReuseQueues(const CollectionReusableView *view) {
    for (auto &[kind, queues] : reuseQueues_) {
        for (auto &[identifier, queue] : queues) {
            queue.erase(
                std::remove_if(
                    queue.begin(), queue.end(), [&](const auto &queued) { return queued.get() == view; }
                ),
                queue.end()
            );
        }
    }
}

std::vector<std::shared_ptr<CollectionReusableView>> SubviewManager::takeAllQueuedViews() {
    std::vector<std::shared_ptr<CollectionReusableView>> views;
    for (auto &[kind, queues] : reuseQueues_) {
        for (auto &[identifier, queue] : queues) {
            views.insert(views.end(), queue.begin(), queue.end());
        }
    }
    reuseQueues_.clear();
    return views;
}

} // namespace uiui::detail::collectionView
