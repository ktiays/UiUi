//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionView/Internal/CollectionViewData.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include "UiUi/Views/CollectionView/CollectionView.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace uiui::detail::collectionView {
namespace {

using namespace geometry;

constexpr double maximumPagesPerAxis = 5;

} // namespace

CollectionViewData::CollectionViewData(
    CollectionView &collectionView, std::shared_ptr<CollectionViewLayout> layout
)
    : collectionViewPointer_(&collectionView), layout_(std::move(layout)) {}

void CollectionViewData::updateItemCounts() {
    globalItemMap_.clear();
    sectionItemCounts_.clear();
    sectionStarts_.clear();
    totalItemCount_ = 0;
    auto &collectionView = *collectionViewPointer_;
    const size_t sections = collectionView.dataSourceNumberOfSections();
    sectionItemCounts_.reserve(sections);
    for (size_t section = 0; section < sections; ++section) {
        const size_t count = collectionView.dataSourceNumberOfItemsInSection(section);
        sectionStarts_.push_back(totalItemCount_);
        sectionItemCounts_.push_back(count);
        totalItemCount_ += count;
    }
    itemCountsAreValid_ = true;
}

size_t CollectionViewData::numberOfSections() {
    if (!itemCountsAreValid_) {
        updateItemCounts();
    }
    return sectionItemCounts_.size();
}

size_t CollectionViewData::numberOfItemsInSection(size_t section) {
    if (!itemCountsAreValid_) {
        updateItemCounts();
    }
    if (section >= sectionItemCounts_.size()) {
        throw std::out_of_range(
            "request for number of items in section " + std::to_string(section) + " when there are only " +
            std::to_string(sectionItemCounts_.size()) + " sections in the collection view"
        );
    }
    return sectionItemCounts_[section];
}

size_t CollectionViewData::numberOfItems() {
    if (!itemCountsAreValid_) {
        updateItemCounts();
    }
    return totalItemCount_;
}

size_t CollectionViewData::numberOfItemsBeforeSection(size_t section) {
    if (!itemCountsAreValid_) {
        updateItemCounts();
    }
    if (section > sectionItemCounts_.size()) {
        throw std::out_of_range(
            "request for number of items before section " + std::to_string(section) +
            " when there are only " + std::to_string(sectionItemCounts_.size()) +
            " sections in the collection view"
        );
    }
    return section == sectionItemCounts_.size() ? totalItemCount_ : sectionStarts_[section];
}

bool CollectionViewData::isIndexPathValid(const IndexPath &indexPath) {
    if (!itemCountsAreValid_) {
        updateItemCounts();
    }
    return indexPath.section < sectionItemCounts_.size() &&
           indexPath.item < sectionItemCounts_[indexPath.section];
}

std::optional<size_t> CollectionViewData::globalIndexForItemAtIndexPath(const IndexPath &indexPath) {
    if (!isIndexPathValid(indexPath)) {
        return std::nullopt;
    }
    return sectionStarts_[indexPath.section] + indexPath.item;
}

std::optional<IndexPath> CollectionViewData::indexPathForItemAtGlobalIndex(size_t globalIndex) {
    if (!itemCountsAreValid_) {
        updateItemCounts();
    }
    if (globalIndex >= totalItemCount_) {
        return std::nullopt;
    }
    const auto found = std::upper_bound(sectionStarts_.begin(), sectionStarts_.end(), globalIndex);
    size_t section = static_cast<size_t>(found - sectionStarts_.begin()) - 1;
    while (globalIndex >= sectionStarts_[section] + sectionItemCounts_[section]) {
        ++section;
    }
    return IndexPath{section, globalIndex - sectionStarts_[section]};
}

bool CollectionViewData::dataSourceMatchesCurrentCounts() {
    auto &collectionView = *collectionViewPointer_;
    if (!collectionView.dataSource() || !itemCountsAreValid_) {
        return false;
    }
    if (collectionView.dataSourceNumberOfSections() != sectionItemCounts_.size()) {
        return false;
    }
    for (size_t section = 0; section < sectionItemCounts_.size(); ++section) {
        if (collectionView.dataSourceNumberOfItemsInSection(section) != sectionItemCounts_[section]) {
            return false;
        }
    }
    return true;
}

void CollectionViewData::prepareToLoadData() {
    if (layoutIsPreparing_) {
        return;
    }
    if (!layoutIsPrepared_ && !layoutLocked_) {
        layoutIsPreparing_ = true;
        try {
            layout_->prepareLayout();
        } catch (...) {
            layoutIsPreparing_ = false;
            throw;
        }
        layoutIsPreparing_ = false;
        layoutIsPrepared_ = true;
    }
    if (!itemCountsAreValid_) {
        updateItemCounts();
    }
    validateContentSize();
}

void CollectionViewData::validateContentSize() {
    if (contentSizeIsValid_ || layoutLocked_) {
        return;
    }
    contentSize_ = layout_->collectionViewContentSize();
    contentSizeIsValid_ = true;
}

ipr::Rect CollectionViewData::collectionViewContentRect() {
    prepareToLoadData();
    return {0, 0, contentSize_.width, contentSize_.height};
}

void CollectionViewData::validateLayoutInRect(ipr::Rect rect) {
    // A targeted invalidation runs prepareLayout again.
    if (layoutLocked_) {
        return;
    }
    if (layoutIsPrepared_ && (!itemsAwaitingValidation_.empty() || !invalidatedSupplementaries_.empty() ||
                              !invalidatedDecorations_.empty())) {
        layoutIsPrepared_ = false;
    }
    prepareToLoadData();
    const auto supplementaries = std::move(invalidatedSupplementaries_);
    invalidatedSupplementaries_.clear();
    for (const auto &[kind, indexPaths] : supplementaries) {
        for (const auto &indexPath : indexPaths) {
            auto &cache = supplementaryAttributes_[kind];
            cache.erase(indexPath);
            if (auto attributes = layout_->layoutAttributesForSupplementaryViewOfKind(kind, indexPath)) {
                cache[indexPath] = attributes;
            }
        }
    }
    const auto decorations = std::move(invalidatedDecorations_);
    invalidatedDecorations_.clear();
    for (const auto &[kind, indexPaths] : decorations) {
        for (const auto &indexPath : indexPaths) {
            auto &cache = decorationAttributes_[kind];
            cache.erase(indexPath);
            if (auto attributes = layout_->layoutAttributesForDecorationViewOfKind(kind, indexPath)) {
                cache[indexPath] = attributes;
            }
        }
    }
    validateAttributesMapInRect(rect);
    const auto awaiting = std::move(itemsAwaitingValidation_);
    itemsAwaitingValidation_.clear();
    for (const auto globalIndex : awaiting) {
        if (globalItemMap_.count(globalIndex)) {
            continue;
        }
        const auto indexPath = indexPathForItemAtGlobalIndex(globalIndex);
        if (!indexPath) {
            continue;
        }
        if (auto attributes = layout_->layoutAttributesForItemAtIndexPath(*indexPath)) {
            setLayoutAttributes(attributes->copy(), globalIndex);
        }
    }
}

void CollectionViewData::validateAttributesMapInRect(ipr::Rect query) {
    if (!isFinite(query)) {
        return;
    }
    if (validLayoutRect_ && contains(*validLayoutRect_, query)) {
        return;
    }
    const auto page = collectionViewPointer_->visibleBounds().size;
    ipr::Rect fault = query;
    if (page.width > 0 && page.height > 0 && std::isfinite(page.width) && std::isfinite(page.height)) {
        validateContentSize();
        fault.origin.x = page.width * std::floor(query.origin.x / page.width);
        fault.size.width = page.width * std::ceil((maxX(query) - fault.origin.x) / page.width);
        fault.origin.y = page.height * std::floor(query.origin.y / page.height);
        fault.size.height = page.height * std::ceil((maxY(query) - fault.origin.y) / page.height);
    }
    if (isEmpty(fault) && (!validLayoutRect_ || isEmpty(*validLayoutRect_))) {
        return;
    }
    ipr::Rect newValid = fault;
    if (validLayoutRect_) {
        const auto merged = unionRect(*validLayoutRect_, fault);
        const bool growsAlongOneAxis = merged.size.width == validLayoutRect_->size.width ||
                                       merged.size.height == validLayoutRect_->size.height;
        if (intersects(fault, *validLayoutRect_) && growsAlongOneAxis &&
            merged.size.height <= maximumPagesPerAxis * page.height &&
            merged.size.width <= maximumPagesPerAxis * page.width) {
            newValid = merged;
            cellFrames_.erase(
                std::remove_if(
                    cellFrames_.begin(),
                    cellFrames_.end(),
                    [&](const auto &entry) { return intersects(entry.first, fault); }
                ),
                cellFrames_.end()
            );
        } else {
            cellFrames_.clear();
        }
    }
    validLayoutRect_ = newValid;
    const auto attributes = layout_->layoutAttributesForElementsInRect(fault);
    for (const auto &element : attributes) {
        if (!element) {
            continue;
        }
        const auto &indexPath = element->indexPath();
        switch (element->representedElementCategory()) {
            case CollectionElementCategory::Cell: {
                const auto globalIndex = globalIndexForItemAtIndexPath(indexPath);
                if (!globalIndex) {
                    // "Received layout attributes with an invalid index path. Attributes will be ignored."
                    continue;
                }
                const auto frame = element->frame();
                if (!isFinite(frame)) {
                    throw std::logic_error("CollectionView received layout attributes with invalid frame");
                }
                cellFrames_.emplace_back(frame, *globalIndex);
                itemsAwaitingValidation_.erase(*globalIndex);
                globalItemMap_[*globalIndex] = element;
                break;
            }
            case CollectionElementCategory::SupplementaryView:
            case CollectionElementCategory::DecorationView: {
                if (element->representedElementKind().empty()) {
                    throw std::logic_error(
                        "elementKind is empty. This probably means you created the "
                        "CollectionViewLayoutAttributes without a representedElementKind"
                    );
                }
                if (indexPath.item != IndexPath::NotFound && indexPath.section >= numberOfSections()) {
                    continue;
                }
                auto &cache =
                    element->representedElementCategory() == CollectionElementCategory::SupplementaryView
                        ? supplementaryAttributes_[element->representedElementKind()]
                        : decorationAttributes_[element->representedElementKind()];
                cache[indexPath] = element;
                break;
            }
        }
    }
    contentSizeIsValid_ = false;
}

void CollectionViewData::setLayoutAttributes(
    const std::shared_ptr<CollectionViewLayoutAttributes> &attributes, size_t globalIndex
) {
    const auto frame = attributes->frame();
    if (!isFinite(frame)) {
        throw std::logic_error("CollectionView received layout attributes with invalid frame");
    }
    cellFrames_.emplace_back(frame, globalIndex);
    itemsAwaitingValidation_.erase(globalIndex);
    globalItemMap_[globalIndex] = attributes;
}

std::vector<size_t> CollectionViewData::indexesOfItemsInRect(ipr::Rect rect) const {
    std::vector<size_t> indexes;
    for (const auto &[frame, globalIndex] : cellFrames_) {
        if (intersects(frame, rect)) {
            indexes.push_back(globalIndex);
        }
    }
    std::sort(indexes.begin(), indexes.end());
    indexes.erase(std::unique(indexes.begin(), indexes.end()), indexes.end());
    return indexes;
}

std::vector<std::shared_ptr<CollectionViewLayoutAttributes>>
CollectionViewData::layoutAttributesForElementsInRect(ipr::Rect rect, bool cellsOnly) {
    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> result;
    if (!isFinite(rect)) {
        return result;
    }
    validateLayoutInRect(rect);
    prepareToLoadData();
    if (layout_->hasOrthogonalScrollingSections()) {
        // _extendedAttributesQueryIncludingOrthogonalScrollingRegions: the layout answers for the scrolled
        // regions of orthogonal sections, whose frames lie outside `rect`, so its answer is used as is and
        // recorded for the per-item lookups.
        for (const auto &element : layout_->layoutAttributesForElementsInRect(rect)) {
            if (!element) {
                continue;
            }
            const auto &indexPath = element->indexPath();
            switch (element->representedElementCategory()) {
                case CollectionElementCategory::Cell: {
                    const auto globalIndex = globalIndexForItemAtIndexPath(indexPath);
                    if (!globalIndex) {
                        continue;
                    }
                    globalItemMap_[*globalIndex] = element;
                    break;
                }
                case CollectionElementCategory::SupplementaryView:
                    if (cellsOnly) {
                        continue;
                    }
                    supplementaryAttributes_[element->representedElementKind()][indexPath] = element;
                    break;
                case CollectionElementCategory::DecorationView:
                    if (cellsOnly) {
                        continue;
                    }
                    decorationAttributes_[element->representedElementKind()][indexPath] = element;
                    break;
            }
            result.push_back(element);
        }
        return result;
    }
    for (const auto globalIndex : indexesOfItemsInRect(rect)) {
        const auto found = globalItemMap_.find(globalIndex);
        if (found != globalItemMap_.end() && intersects(found->second->frame(), rect)) {
            result.push_back(found->second);
        }
    }
    if (cellsOnly) {
        return result;
    }
    for (const auto *cache : {&supplementaryAttributes_, &decorationAttributes_}) {
        for (const auto &[kind, elements] : *cache) {
            for (const auto &[indexPath, attributes] : elements) {
                if (intersects(attributes->frame(), rect)) {
                    result.push_back(attributes);
                }
            }
        }
    }
    return result;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewData::layoutAttributesForItemAtIndexPath(const IndexPath &indexPath) {
    prepareToLoadData();
    const auto globalIndex = globalIndexForItemAtIndexPath(indexPath);
    if (!globalIndex) {
        return nullptr;
    }
    return layoutAttributesForGlobalItemIndex(*globalIndex);
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewData::layoutAttributesForGlobalItemIndex(size_t globalIndex) {
    const auto found = globalItemMap_.find(globalIndex);
    if (found != globalItemMap_.end()) {
        return found->second;
    }
    if (layoutLocked_) {
        return nullptr;
    }
    const auto indexPath = indexPathForItemAtGlobalIndex(globalIndex);
    if (!indexPath) {
        return nullptr;
    }
    auto attributes = layout_->layoutAttributesForItemAtIndexPath(*indexPath);
    if (!attributes) {
        return nullptr;
    }
    attributes = attributes->copy();
    setLayoutAttributes(attributes, globalIndex);
    return attributes;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewData::layoutAttributesForSupplementaryElementOfKind(
    const std::string &kind, const IndexPath &indexPath
) {
    prepareToLoadData();
    if (indexPath.item != IndexPath::NotFound && indexPath.section >= numberOfSections()) {
        throw std::out_of_range(
            "request for layout attributes for supplementary view \"" + kind + "\" in section " +
            std::to_string(indexPath.section) + " when there are only " + std::to_string(numberOfSections()) +
            " sections in the collection view"
        );
    }
    auto &cache = supplementaryAttributes_[kind];
    const auto found = cache.find(indexPath);
    if (found != cache.end()) {
        return found->second;
    }
    if (layoutLocked_) {
        return nullptr;
    }
    auto attributes = layout_->layoutAttributesForSupplementaryViewOfKind(kind, indexPath);
    if (attributes) {
        cache[indexPath] = attributes;
    }
    return attributes;
}

std::shared_ptr<CollectionViewLayoutAttributes> CollectionViewData::layoutAttributesForDecorationViewOfKind(
    const std::string &kind, const IndexPath &indexPath
) {
    prepareToLoadData();
    auto &cache = decorationAttributes_[kind];
    const auto found = cache.find(indexPath);
    if (found != cache.end()) {
        return found->second;
    }
    if (layoutLocked_) {
        return nullptr;
    }
    auto attributes = layout_->layoutAttributesForDecorationViewOfKind(kind, indexPath);
    if (attributes) {
        cache[indexPath] = attributes;
    }
    return attributes;
}

std::vector<std::shared_ptr<CollectionViewLayoutAttributes>>
CollectionViewData::existingAuxiliaryLayoutAttributes() const {
    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> result;
    for (const auto *cache : {&supplementaryAttributes_, &decorationAttributes_}) {
        for (const auto &[kind, elements] : *cache) {
            for (const auto &[indexPath, attributes] : elements) {
                result.push_back(attributes);
            }
        }
    }
    return result;
}

std::set<std::string> CollectionViewData::knownSupplementaryElementKinds() const {
    std::set<std::string> kinds;
    for (const auto &[kind, elements] : supplementaryAttributes_) {
        kinds.insert(kind);
    }
    return kinds;
}

std::set<std::string> CollectionViewData::knownDecorationElementKinds() const {
    std::set<std::string> kinds;
    for (const auto &[kind, elements] : decorationAttributes_) {
        kinds.insert(kind);
    }
    return kinds;
}

void CollectionViewData::invalidate(bool keepItemCounts) {
    if (layoutLocked_) {
        return;
    }
    if (!keepItemCounts) {
        itemCountsAreValid_ = false;
    }
    validLayoutRect_.reset();
    cellFrames_.clear();
    contentSizeIsValid_ = false;
    layoutIsPrepared_ = false;
    supplementaryAttributes_.clear();
    decorationAttributes_.clear();
    itemsAwaitingValidation_.clear();
    invalidatedSupplementaries_.clear();
    invalidatedDecorations_.clear();
    globalItemMap_.clear();
}

void CollectionViewData::invalidateItemsAtIndexPaths(const std::set<IndexPath> &indexPaths) {
    for (const auto &indexPath : indexPaths) {
        const auto globalIndex = globalIndexForItemAtIndexPath(indexPath);
        if (!globalIndex) {
            throw std::out_of_range("attempting to invalidate an item at an invalid indexPath");
        }
        itemsAwaitingValidation_.insert(*globalIndex);
        globalItemMap_.erase(*globalIndex);
        cellFrames_.erase(
            std::remove_if(
                cellFrames_.begin(),
                cellFrames_.end(),
                [&](const auto &entry) { return entry.second == *globalIndex; }
            ),
            cellFrames_.end()
        );
    }
}

void CollectionViewData::invalidateSupplementaryIndexPaths(
    const std::map<std::string, std::set<IndexPath>> &indexPaths
) {
    for (const auto &[kind, paths] : indexPaths) {
        invalidatedSupplementaries_[kind].insert(paths.begin(), paths.end());
    }
}

void CollectionViewData::invalidateDecorationIndexPaths(
    const std::map<std::string, std::set<IndexPath>> &indexPaths
) {
    for (const auto &[kind, paths] : indexPaths) {
        invalidatedDecorations_[kind].insert(paths.begin(), paths.end());
    }
}

} // namespace uiui::detail::collectionView
