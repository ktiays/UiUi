//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionView/Internal/CollectionViewContextMenuInteraction/CollectionViewContextMenuInteraction.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Views/CollectionView/CollectionView.h"
#include "UiUi/Views/Control/Control.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::collectionView {
class CollectionViewContextMenuInteraction::Delegate final : public ContextMenuInteractionDelegate {
    public:
    std::shared_ptr<ContextMenuConfiguration>
    configurationForMenuAtLocation(ContextMenuInteraction &interaction, ipr::Point point) override {
        const auto collection = std::static_pointer_cast<CollectionView>(interaction.view());
        const auto delegate = collection ? collection->delegate() : nullptr;
        if (!delegate) {
            return nullptr;
        }
        const auto indexPath = collection->indexPathForItemAtPoint(point);
        std::vector<IndexPath> paths;
        secondaryPreviews_.clear();
        if (indexPath) {
            const auto row = collection->cellForItemAtIndexPath(*indexPath);
            for (auto hit = collection->hitTest(point); hit && hit != row && hit != collection;
                 hit = hit->superview()) {
                if (const auto control = std::dynamic_pointer_cast<Control>(hit);
                    control && control->isEnabled()) {
                    return nullptr;
                }
            }
            paths = collection->indexPathsForSelectedItems();
            if (std::find(paths.begin(), paths.end(), *indexPath) == paths.end()) {
                paths = {*indexPath};
            } else {
                for (const auto &selectedPath : paths) {
                    if (selectedPath == *indexPath) {
                        continue;
                    }
                    if (const auto cell = collection->cellForItemAtIndexPath(selectedPath)) {
                        secondaryPreviews_.push_back(cell);
                    }
                }
            }
            preview_ = row;
        } else {
            preview_.reset();
        }
        return delegate->contextMenuConfigurationForItemsAtIndexPaths(*collection, paths, point);
    }

    void willDisplayMenu(
        ContextMenuInteraction &interaction, const ContextMenuConfiguration &configuration
    ) override {
        const auto collection = std::static_pointer_cast<CollectionView>(interaction.view());
        if (const auto delegate = collection ? collection->delegate() : nullptr) {
            delegate->willDisplayContextMenu(*collection, configuration);
        }
    }

    void
    willEnd(ContextMenuInteraction &interaction, const ContextMenuConfiguration &configuration) override {
        const auto collection = std::static_pointer_cast<CollectionView>(interaction.view());
        if (const auto delegate = collection ? collection->delegate() : nullptr) {
            delegate->willEndContextMenuInteraction(*collection, configuration);
        }
    }

    void willPerformPreviewActionForMenu(
        ContextMenuInteraction &interaction, const ContextMenuConfiguration &configuration
    ) override {
        const auto collection = std::static_pointer_cast<CollectionView>(interaction.view());
        if (const auto delegate = collection ? collection->delegate() : nullptr) {
            delegate->willPerformPreviewActionForMenuWithConfiguration(*collection, configuration);
        }
    }

    std::weak_ptr<CollectionViewCell> preview_;
    std::vector<std::weak_ptr<CollectionViewCell>> secondaryPreviews_;
};

CollectionViewContextMenuInteraction::CollectionViewContextMenuInteraction()
    : CollectionViewContextMenuInteraction(std::make_shared<Delegate>()) {}

CollectionViewContextMenuInteraction::CollectionViewContextMenuInteraction(std::shared_ptr<Delegate> delegate)
    : ContextMenuInteraction(delegate), collectionDelegate_(std::move(delegate)) {}

void CollectionViewContextMenuInteraction::cellWillBeReused(const std::shared_ptr<View> &cell) {
    bool affected = collectionDelegate_->preview_.lock() == cell;
    if (!affected) {
        for (const auto &weak : collectionDelegate_->secondaryPreviews_) {
            if (weak.lock() == cell) {
                affected = true;
                break;
            }
        }
    }
    if (affected) {
        collectionDelegate_->preview_.reset();
        collectionDelegate_->secondaryPreviews_.clear();
        dismissMenu();
    }
}

std::shared_ptr<View> CollectionViewContextMenuInteraction::previewSourceAtLocation(ipr::Point point) const {
    const auto collection = std::static_pointer_cast<CollectionView>(view());
    const auto row = collectionDelegate_->preview_.lock();
    const auto path = collection ? collection->indexPathForItemAtPoint(point) : std::nullopt;
    return path && collection->cellForItemAtIndexPath(*path) == row ? row : nullptr;
}

std::vector<std::shared_ptr<View>>
CollectionViewContextMenuInteraction::secondaryPreviewSourcesAtLocation(ipr::Point point) const {
    const auto primary = previewSourceAtLocation(point);
    const auto window = primary ? primary->window() : nullptr;
    if (!primary || !window) {
        return {};
    }
    const auto primaryBounds = primary->bounds();
    const auto primaryCenter = primary->convertPointToView(
        {primaryBounds.origin.x + primaryBounds.size.width / 2,
         primaryBounds.origin.y + primaryBounds.size.height / 2},
        window
    );
    if (!primaryCenter) {
        return {};
    }

    struct Entry {
        std::shared_ptr<View> view;
        double distance = 0;
    };

    std::vector<Entry> entries;
    for (const auto &weak : collectionDelegate_->secondaryPreviews_) {
        const auto cell = weak.lock();
        if (!cell || cell == primary || cell->window() != window) {
            continue;
        }
        const auto cellBounds = cell->bounds();
        const auto cellCenter = cell->convertPointToView(
            {cellBounds.origin.x + cellBounds.size.width / 2,
             cellBounds.origin.y + cellBounds.size.height / 2},
            window
        );
        if (!cellCenter) {
            continue;
        }
        const double distance =
            std::hypot(cellCenter->x - primaryCenter->x, cellCenter->y - primaryCenter->y);
        entries.push_back({cell, distance});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry &first, const Entry &second) {
        return first.distance < second.distance;
    });
    std::vector<std::shared_ptr<View>> result;
    result.reserve(entries.size());
    for (auto &entry : entries) {
        result.push_back(std::move(entry.view));
    }
    return result;
}
} // namespace uiui::detail::collectionView
