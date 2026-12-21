//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionViewFlowLayout/CollectionViewFlowLayout.h"
#include "Source/Views/CollectionView/Internal/CollectionViewData.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include "Source/Views/CollectionViewFlowLayout/Internal/FlowLayoutInfo.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace uiui {

using namespace detail::flowLayout;
using namespace detail::collectionView::geometry;

CollectionViewFlowLayout::CollectionViewFlowLayout() = default;

CollectionViewFlowLayout::~CollectionViewFlowLayout() = default;

// MARK: - Properties

void CollectionViewFlowLayout::invalidateAfterSetterChange() {
    // The setters invalidate only when the layout has been computed.
    if (layoutComputed_) {
        invalidateLayout();
    }
}

void CollectionViewFlowLayout::setScrollDirection(CollectionViewScrollDirection direction) {
    if (direction == scrollDirection_) {
        return;
    }
    scrollDirection_ = direction;
    invalidateAfterSetterChange();
}

void CollectionViewFlowLayout::setMinimumLineSpacing(double spacing) {
    if (spacing == lineSpacing_) {
        return;
    }
    lineSpacing_ = spacing;
    invalidateAfterSetterChange();
}

void CollectionViewFlowLayout::setMinimumInteritemSpacing(double spacing) {
    if (spacing == interitemSpacing_) {
        return;
    }
    interitemSpacing_ = spacing;
    invalidateAfterSetterChange();
}

void CollectionViewFlowLayout::setItemSize(ipr::Size size) {
    if (size == itemSize_) {
        return;
    }
    itemSize_ = size;
    invalidateAfterSetterChange();
}

void CollectionViewFlowLayout::setEstimatedItemSize(ipr::Size size) {
    if (size == estimatedItemSize_) {
        return;
    }
    estimatedItemSize_ = size;
    if (estimatesSizes()) {
        resetCachedItems();
    }
    auto context = makeInvalidationContext();
    context->invalidateEverything_ = true;
    invalidateLayoutUsingContext(context);
}

void CollectionViewFlowLayout::setSectionInset(EdgeInsets inset) {
    if (inset == sectionInset_) {
        return;
    }
    sectionInset_ = inset;
    invalidateAfterSetterChange();
}

void CollectionViewFlowLayout::setHeaderReferenceSize(ipr::Size size) {
    if (size == headerReferenceSize_) {
        return;
    }
    headerReferenceSize_ = size;
    invalidateAfterSetterChange();
}

void CollectionViewFlowLayout::setFooterReferenceSize(ipr::Size size) {
    if (size == footerReferenceSize_) {
        return;
    }
    footerReferenceSize_ = size;
    invalidateAfterSetterChange();
}

CollectionViewLayoutAxis CollectionViewFlowLayout::layoutAxis() const {
    return scrollDirection_ == CollectionViewScrollDirection::Vertical ? CollectionViewLayoutAxis::Vertical
                                                                       : CollectionViewLayoutAxis::Horizontal;
}

bool CollectionViewFlowLayout::estimatesSizes() const {
    return estimatedItemSize_ != ipr::Size{};
}

ipr::Size CollectionViewFlowLayout::effectiveEstimatedItemSize() const {
    // _effectiveEstimatedItemSize: the mean of the measured sizes for the automatic size.
    if (estimatedItemSize_ == CollectionViewFlowLayoutAutomaticSize) {
        if (measuredCount_ == 0) {
            return {50, 50};
        }
        const double count = static_cast<double>(measuredCount_);
        return {measuredSum_.width / count, measuredSum_.height / count};
    }
    return estimatedItemSize_;
}

// MARK: - Metrics

double CollectionViewFlowLayout::dimension() const {
    // _dimensionFromCollectionView: the bounds less the content inset across the scroll direction.
    const auto view = collectionView();
    if (!view) {
        return 0;
    }
    const auto size = view->bounds().size;
    const auto inset = view->adjustedContentInset();
    if (scrollDirection_ == CollectionViewScrollDirection::Vertical) {
        return std::max(0.0, size.width - inset.left_ - inset.right_);
    }
    return std::max(0.0, size.height - inset.top_ - inset.bottom_);
}

bool CollectionViewFlowLayout::boundsAndInsetsAreValidForReferenceDimension() const {
    return dimension() > 0;
}

EdgeInsets CollectionViewFlowLayout::adjustedSectionInset(EdgeInsets inset, bool horizontalAxis) const {
    // _adjustedSectionInsetForSectionInset:forAxis:.
    const auto view = collectionView();
    if (!view || sectionInsetReference_ == CollectionViewFlowLayoutSectionInsetReference::FromContentInset) {
        return {};
    }
    const auto reference =
        sectionInsetReference_ == CollectionViewFlowLayoutSectionInsetReference::FromLayoutMargins
            ? view->layoutMargins()
            : view->safeAreaInsets();
    const auto adjusted = view->adjustedContentInset();
    if (horizontalAxis) {
        inset.left = std::max(inset.left + reference.left - adjusted.left_, 0.0);
        inset.right = std::max(inset.right + reference.right - adjusted.right_, 0.0);
    } else {
        inset.top = std::max(inset.top + reference.top - adjusted.top_, 0.0);
        inset.bottom = std::max(inset.bottom + reference.bottom - adjusted.bottom_, 0.0);
    }
    return inset;
}

void CollectionViewFlowLayout::getSizingInfos() {
    const auto view = collectionView();
    if (!view) {
        return;
    }
    const auto delegate = std::dynamic_pointer_cast<CollectionViewDelegateFlowLayout>(view->delegate());
    const bool horizontal = scrollDirection_ == CollectionViewScrollDirection::Horizontal;
    const bool estimating = estimatesSizes();
    const double reference = dimension();
    data_ = std::make_unique<FlowLayoutInfo>();
    data_->horizontal = horizontal;
    const size_t sections = numberOfSections();
    // A delegate that answers nothing for the first item does not implement the method.
    bool delegateSuppliesSizes = false;
    if (delegate && !estimating) {
        for (size_t section = 0; section < sections; ++section) {
            if (numberOfItemsInSection(section) > 0) {
                delegateSuppliesSizes =
                    delegate->sizeForItemAtIndexPath(*view, *this, {section, 0}).has_value();
                break;
            }
        }
    }
    const bool uniform = !delegateSuppliesSizes && !estimating;
    for (size_t section = 0; section < sections; ++section) {
        auto &info = data_->sections.emplace_back();
        info.itemsCount = numberOfItemsInSection(section);
        if (!uniform) {
            info.fixedItemSize = false;
            info.items.resize(info.itemsCount);
            for (size_t item = 0; item < info.itemsCount; ++item) {
                ipr::Size size = itemSize_;
                if (estimating) {
                    size = effectiveEstimatedItemSize();
                    const auto measured = measuredSizes_.find({section, item});
                    if (measured != measuredSizes_.end() &&
                        (horizontal ? measured->second.height : measured->second.width) < reference) {
                        size = measured->second;
                    }
                } else if (
                    const auto supplied = delegate->sizeForItemAtIndexPath(*view, *this, {section, item})
                ) {
                    size = *supplied;
                }
                if (size.width < 0 || size.height < 0) {
                    throw std::invalid_argument("CollectionViewFlowLayout item sizes must not be negative");
                }
                info.items[item].size = size;
            }
            // Equal sizes use the grid arithmetic instead of lines.
            if (!estimating && !info.items.empty() &&
                std::all_of(info.items.begin(), info.items.end(), [&](const auto &item) {
                    return item.size == info.items.front().size;
                })) {
                info.itemSize = info.items.front().size;
                info.items.clear();
                info.fixedItemSize = true;
            } else if (!estimating && info.items.empty()) {
                info.itemSize = itemSize_;
                info.fixedItemSize = true;
            }
        } else {
            info.fixedItemSize = true;
            info.itemSize = itemSize_;
        }
        auto margins = sectionInset_;
        if (delegate) {
            if (const auto inset = delegate->insetForSectionAtIndex(*view, *this, section)) {
                margins = *inset;
            }
        }
        if (sectionInsetReference_ != CollectionViewFlowLayoutSectionInsetReference::FromContentInset) {
            // The reference applies across the scroll direction here.
            margins = adjustedSectionInset(margins, !horizontal);
        }
        info.margins = margins;
        info.interItemSpacing = interitemSpacing_;
        info.lineSpacing = lineSpacing_;
        ipr::Size header = headerReferenceSize_;
        ipr::Size footer = footerReferenceSize_;
        if (delegate) {
            if (const auto spacing =
                    delegate->minimumInteritemSpacingForSectionAtIndex(*view, *this, section)) {
                info.interItemSpacing = *spacing;
            }
            if (const auto spacing = delegate->minimumLineSpacingForSectionAtIndex(*view, *this, section)) {
                info.lineSpacing = *spacing;
            }
            if (const auto size = delegate->referenceSizeForHeaderInSection(*view, *this, section)) {
                header = *size;
            }
            if (const auto size = delegate->referenceSizeForFooterInSection(*view, *this, section)) {
                footer = *size;
            }
        }
        info.headerDimension = horizontal ? header.width : header.height;
        info.footerDimension = horizontal ? footer.width : footer.height;
    }
}

void CollectionViewFlowLayout::updateItemsLayout() {
    // Sections stack along the scroll direction without spacing.
    const double reference = dimension();
    if (reference == 0 || !data_) {
        return;
    }
    const bool horizontal = data_->horizontal;
    data_->dimension = reference;
    double offset = 0;
    EdgeInsets lead;
    if (sectionInsetReference_ != CollectionViewFlowLayoutSectionInsetReference::FromContentInset) {
        lead = adjustedSectionInset({}, horizontal);
        offset += horizontal ? lead.left : lead.top;
    }
    const bool estimating = estimatesSizes();
    for (auto &section : data_->sections) {
        section.computeLayout(*data_, estimating);
        if (horizontal) {
            section.frame.origin.x = offset;
            offset += section.frame.size.width;
        } else {
            section.frame.origin.y = offset;
            offset += section.frame.size.height;
        }
    }
    offset += horizontal ? lead.right : lead.bottom;
    currentLayoutSize_ = horizontal ? ipr::Size{offset, reference} : ipr::Size{reference, offset};
    data_->contentSize = currentLayoutSize_;
}

void CollectionViewFlowLayout::fetchItemsInfo() {
    if (layoutComputed_ || !boundsAndInsetsAreValidForReferenceDimension()) {
        return;
    }
    if (!metricsValid_ || !data_) {
        getSizingInfos();
        metricsValid_ = true;
    }
    updateItemsLayout();
    layoutComputed_ = true;
}

void CollectionViewFlowLayout::resetCachedItems() {
    cachedItemAttributes_.clear();
}

// MARK: - Layout

void CollectionViewFlowLayout::prepareLayout() {
    CollectionViewLayout::prepareLayout();
    fetchItemsInfo();
}

ipr::Size CollectionViewFlowLayout::collectionViewContentSize() {
    fetchItemsInfo();
    return currentLayoutSize_;
}

std::optional<ipr::Rect> CollectionViewFlowLayout::frameForItem(const IndexPath &indexPath) const {
    // _frameForItem:inSection:usingData:: origins are rounded to the screen scale, sizes are not.
    if (!data_ || indexPath.section >= data_->sections.size()) {
        return std::nullopt;
    }
    const auto &section = data_->sections[indexPath.section];
    if (indexPath.item >= section.itemsCount) {
        return std::nullopt;
    }
    const auto local = section.frameForItem(indexPath.item, *data_);
    const double scale = displayScale();
    return ipr::Rect{
        roundToScale(section.frame.origin.x + local.origin.x, scale),
        roundToScale(section.frame.origin.y + local.origin.y, scale),
        local.size.width,
        local.size.height,
    };
}

ipr::Rect CollectionViewFlowLayout::visibleRect() const {
    const auto view = collectionView();
    if (!view) {
        return {};
    }
    const auto contentInset = view->adjustedContentInset();
    return inset(
        view->bounds(), contentInset.top_, contentInset.left_, contentInset.bottom_, contentInset.right_
    );
}

std::optional<ipr::Rect>
CollectionViewFlowLayout::frameForHeaderInSection(size_t index, ipr::Rect visible) const {
    // _frameForHeaderInSection:usingData:.
    if (!data_ || index >= data_->sections.size()) {
        return std::nullopt;
    }
    const auto &section = data_->sections[index];
    if (section.headerFrame == ipr::Rect{}) {
        return std::nullopt;
    }
    auto frame = offset(section.headerFrame, section.frame.origin.x, section.frame.origin.y);
    if (sectionHeadersPinToVisibleBounds_) {
        if (!data_->horizontal) {
            frame.origin.y = std::max(frame.origin.y, minY(visible));
            if (maxY(frame) + section.footerFrame.size.height > maxY(section.frame)) {
                frame.origin.y = maxY(section.frame) - (section.footerFrame.size.height + frame.size.height);
            }
        } else {
            frame.origin.x = std::max(frame.origin.x, minX(visible));
            if (maxX(frame) + section.footerFrame.size.width > maxX(section.frame)) {
                frame.origin.x = maxX(section.frame) - (section.footerFrame.size.width + frame.size.width);
            }
        }
    }
    const double scale = displayScale();
    frame.origin = {roundToScale(frame.origin.x, scale), roundToScale(frame.origin.y, scale)};
    return frame;
}

std::optional<ipr::Rect>
CollectionViewFlowLayout::frameForFooterInSection(size_t index, ipr::Rect visible) const {
    // _frameForFooterInSection:usingData:.
    if (!data_ || index >= data_->sections.size()) {
        return std::nullopt;
    }
    const auto &section = data_->sections[index];
    if (section.footerFrame == ipr::Rect{}) {
        return std::nullopt;
    }
    auto frame = offset(section.footerFrame, section.frame.origin.x, section.frame.origin.y);
    if (sectionFootersPinToVisibleBounds_) {
        if (!data_->horizontal) {
            if (maxY(visible) < maxY(frame)) {
                frame.origin.y = maxY(visible) - frame.size.height;
            }
            if (minY(frame) - section.headerFrame.size.height < minY(section.frame)) {
                frame.origin.y = section.headerFrame.size.height + minY(section.frame);
            }
        } else {
            if (maxX(visible) < maxX(frame)) {
                frame.origin.x = maxX(visible) - frame.size.width;
            }
            if (minX(frame) - section.headerFrame.size.width < minX(section.frame)) {
                frame.origin.x = section.headerFrame.size.width + minX(section.frame);
            }
        }
    }
    const double scale = displayScale();
    frame.origin = {roundToScale(frame.origin.x, scale), roundToScale(frame.origin.y, scale)};
    return frame;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewFlowLayout::layoutAttributesForItemAtIndexPath(const IndexPath &indexPath) {
    fetchItemsInfo();
    const auto cached = cachedItemAttributes_.find(indexPath);
    if (cached != cachedItemAttributes_.end()) {
        return cached->second;
    }
    const auto frame = frameForItem(indexPath);
    if (!frame) {
        return nullptr;
    }
    auto attributes = CollectionViewLayoutAttributes::forCell(indexPath);
    attributes->setFrame(*frame);
    cachedItemAttributes_[indexPath] = attributes;
    return attributes;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewFlowLayout::layoutAttributesForSupplementaryViewOfKind(
    const std::string &elementKind, const IndexPath &indexPath
) {
    // Headers and footers only; zIndex 10.
    fetchItemsInfo();
    std::optional<ipr::Rect> frame;
    if (elementKind == CollectionElementKindSectionHeader) {
        frame = frameForHeaderInSection(indexPath.section, visibleRect());
    } else if (elementKind == CollectionElementKindSectionFooter) {
        frame = frameForFooterInSection(indexPath.section, visibleRect());
    }
    if (!frame) {
        return nullptr;
    }
    auto attributes =
        CollectionViewLayoutAttributes::forSupplementaryView(elementKind, {indexPath.section, 0});
    attributes->setFrame(*frame);
    attributes->setZIndex(10);
    return attributes;
}

std::vector<std::shared_ptr<CollectionViewLayoutAttributes>>
CollectionViewFlowLayout::layoutAttributesForElementsInRect(ipr::Rect rect) {
    // Items, then headers, then footers.
    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> result;
    fetchItemsInfo();
    if (!data_ || isEmpty(rect)) {
        return result;
    }
    const bool vertical = !data_->horizontal;
    for (size_t index = 0; index < data_->sections.size(); ++index) {
        const auto &section = data_->sections[index];
        if (section.itemsCount == 0 || !intersects(section.frame, rect)) {
            continue;
        }
        const auto addItem = [&](size_t item) {
            const auto attributes = layoutAttributesForItemAtIndexPath({index, item});
            if (attributes && intersects(attributes->frame(), rect)) {
                result.push_back(attributes);
            }
        };
        if (section.fixedItemSize && section.rows.empty()) {
            // Grid indexing over the rows the rect crosses.
            const double itemCross = vertical ? section.itemSize.height : section.itemSize.width;
            const double pitch = itemCross + section.lineSpacing;
            const double crossStart =
                (vertical ? minY(rect) - section.frame.origin.y : minX(rect) - section.frame.origin.x);
            const double crossEnd =
                (vertical ? maxY(rect) - section.frame.origin.y : maxX(rect) - section.frame.origin.x);
            const size_t perRow = std::max<size_t>(1, section.itemsByRowCount);
            const size_t rowsCount = (section.itemsCount + perRow - 1) / perRow;
            size_t firstRow = 0;
            if (crossStart > section.otherMargin && pitch > 0) {
                firstRow = static_cast<size_t>(
                    std::max(0.0, std::floor((crossStart - section.otherMargin) / pitch))
                );
            }
            size_t lastRow = rowsCount;
            if (pitch > 0) {
                lastRow = std::min(
                    rowsCount,
                    static_cast<size_t>(std::max(0.0, std::floor((crossEnd - section.otherMargin) / pitch))) +
                        1
                );
            }
            for (size_t row = firstRow; row < lastRow; ++row) {
                for (size_t column = 0; column < perRow; ++column) {
                    const size_t item = row * perRow + column;
                    if (item >= section.itemsCount) {
                        break;
                    }
                    addItem(item);
                }
            }
        } else {
            for (const auto &row : section.rows) {
                if (!intersects(offset(row.rowFrame, section.frame.origin.x, section.frame.origin.y), rect)) {
                    continue;
                }
                for (const auto item : row.items) {
                    addItem(item);
                }
            }
        }
    }
    const auto visible = visibleRect();
    for (size_t index = 0; index < data_->sections.size(); ++index) {
        const auto &section = data_->sections[index];
        if (section.headerDimension <= 0 || !intersects(section.frame, rect)) {
            continue;
        }
        if (const auto frame = frameForHeaderInSection(index, visible); frame && intersects(*frame, rect)) {
            result.push_back(
                layoutAttributesForSupplementaryViewOfKind(CollectionElementKindSectionHeader, {index, 0})
            );
        }
    }
    for (size_t index = 0; index < data_->sections.size(); ++index) {
        const auto &section = data_->sections[index];
        if (section.footerDimension <= 0 || !intersects(section.frame, rect)) {
            continue;
        }
        if (const auto frame = frameForFooterInSection(index, visible); frame && intersects(*frame, rect)) {
            result.push_back(
                layoutAttributesForSupplementaryViewOfKind(CollectionElementKindSectionFooter, {index, 0})
            );
        }
    }
    return result;
}

// MARK: - Invalidation

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewFlowLayout::makeInvalidationContext() const {
    return std::make_shared<CollectionViewFlowLayoutInvalidationContext>();
}

bool CollectionViewFlowLayout::shouldInvalidateLayoutForBoundsChange(ipr::Rect newBounds) {
    const auto view = collectionView();
    if (!view) {
        return false;
    }
    const auto old = view->bounds();
    if ((sectionHeadersPinToVisibleBounds_ || sectionFootersPinToVisibleBounds_) && data_) {
        for (size_t index = 0; index < data_->sections.size(); ++index) {
            if (sectionHeadersPinToVisibleBounds_) {
                const auto oldFrame = frameForHeaderInSection(index, old);
                const auto newFrame = frameForHeaderInSection(index, newBounds);
                if ((oldFrame && intersects(*oldFrame, old)) ||
                    (newFrame && intersects(*newFrame, newBounds))) {
                    return true;
                }
            }
            if (sectionFootersPinToVisibleBounds_) {
                const auto oldFrame = frameForFooterInSection(index, old);
                const auto newFrame = frameForFooterInSection(index, newBounds);
                if ((oldFrame && intersects(*oldFrame, old)) ||
                    (newFrame && intersects(*newFrame, newBounds))) {
                    return true;
                }
            }
        }
    }
    if (scrollDirection_ == CollectionViewScrollDirection::Vertical) {
        return newBounds.size.width != old.size.width || newBounds.origin.x != old.origin.x;
    }
    return newBounds.size.height != old.size.height || newBounds.origin.y != old.origin.y;
}

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewFlowLayout::invalidationContextForBoundsChange(ipr::Rect newBounds) {
    // A change across the scroll direction recomputes the lines with the delegate metrics kept; otherwise
    // only the pinned headers and footers are invalidated.
    auto context = std::static_pointer_cast<CollectionViewFlowLayoutInvalidationContext>(
        CollectionViewLayout::invalidationContextForBoundsChange(newBounds)
    );
    context->setInvalidateFlowLayoutDelegateMetrics(false);
    context->setInvalidateFlowLayoutAttributes(false);
    const auto view = collectionView();
    if (!view) {
        return context;
    }
    const auto old = view->bounds();
    const bool crossChanged =
        scrollDirection_ == CollectionViewScrollDirection::Vertical
            ? newBounds.size.width != old.size.width || newBounds.origin.x != old.origin.x
            : newBounds.size.height != old.size.height || newBounds.origin.y != old.origin.y;
    if (estimatesSizes()) {
        context->retainExistingSizingInfoForEstimates_ = true;
        if (crossChanged) {
            context->setInvalidateFlowLayoutAttributes(true);
        }
    } else if (crossChanged) {
        context->setInvalidateFlowLayoutAttributes(true);
    }
    if (!crossChanged && data_) {
        const auto region = unionRect(old, newBounds);
        std::vector<IndexPath> headers;
        std::vector<IndexPath> footers;
        for (size_t index = 0; index < data_->sections.size(); ++index) {
            const auto &section = data_->sections[index];
            if (!intersects(section.frame, region)) {
                continue;
            }
            if (sectionHeadersPinToVisibleBounds_ && section.headerDimension > 0) {
                headers.push_back({index, 0});
            }
            if (sectionFootersPinToVisibleBounds_ && section.footerDimension > 0) {
                footers.push_back({index, 0});
            }
        }
        context->invalidateSupplementaryElementsOfKind(CollectionElementKindSectionHeader, headers);
        context->invalidateSupplementaryElementsOfKind(CollectionElementKindSectionFooter, footers);
    }
    return context;
}

void CollectionViewFlowLayout::invalidateLayoutWithContext(
    const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context
) {
    const auto flow = std::dynamic_pointer_cast<CollectionViewFlowLayoutInvalidationContext>(context);
    if (!flow) {
        throw std::invalid_argument(
            "CollectionViewFlowLayout requires a CollectionViewFlowLayoutInvalidationContext"
        );
    }
    const auto view = collectionView();
    if (estimatesSizes() && (context->retainExistingSizingInfoForEstimates_ ||
                             (context->intent() == CollectionViewLayoutInvalidationIntent::ReloadData &&
                              view && view->collectionViewData_->dataSourceMatchesCurrentCounts()))) {
        // Measured sizes survive; batch updates shift them with their items.
        bool discard = false;
        std::vector<CollectionViewUpdateItem> deletes;
        std::vector<CollectionViewUpdateItem> inserts;
        for (const auto &item : context->updateItems()) {
            if (item.updateAction() == CollectionUpdateAction::Move ||
                item.updateAction() == CollectionUpdateAction::Reload) {
                discard = true;
            } else if (item.updateAction() == CollectionUpdateAction::Delete) {
                deletes.push_back(item);
            } else if (item.updateAction() == CollectionUpdateAction::Insert) {
                inserts.push_back(item);
            }
        }
        if (discard) {
            measuredSizes_.clear();
        } else {
            for (const auto &item : deletes) {
                const auto indexPath = *item.indexPathBeforeUpdate();
                std::map<IndexPath, ipr::Size> shifted;
                for (const auto &[path, size] : measuredSizes_) {
                    if (item.isSectionOperation()) {
                        if (path.section == indexPath.section) {
                            continue;
                        }
                        shifted[{
                            path.section > indexPath.section ? path.section - 1 : path.section, path.item
                        }] = size;
                    } else if (path.section == indexPath.section && path.item >= indexPath.item) {
                        if (path.item != indexPath.item) {
                            shifted[{path.section, path.item - 1}] = size;
                        }
                    } else {
                        shifted[path] = size;
                    }
                }
                measuredSizes_ = std::move(shifted);
            }
            for (const auto &item : inserts) {
                const auto indexPath = *item.indexPathAfterUpdate();
                std::map<IndexPath, ipr::Size> shifted;
                for (const auto &[path, size] : measuredSizes_) {
                    if (item.isSectionOperation()) {
                        shifted[{
                            path.section >= indexPath.section ? path.section + 1 : path.section, path.item
                        }] = size;
                    } else if (path.section == indexPath.section && path.item >= indexPath.item) {
                        shifted[{path.section, path.item + 1}] = size;
                    } else {
                        shifted[path] = size;
                    }
                }
                measuredSizes_ = std::move(shifted);
            }
        }
        metricsValid_ = false;
        layoutComputed_ = false;
        resetCachedItems();
    } else {
        if ((flow->invalidateFlowLayoutAttributes() || context->invalidateDataSourceCounts()) &&
            layoutComputed_) {
            layoutComputed_ = false;
            resetCachedItems();
            if (flow->invalidateFlowLayoutDelegateMetrics() || estimatesSizes()) {
                metricsValid_ = false;
                if (estimatesSizes()) {
                    measuredSizes_.clear();
                    measuredSum_ = {};
                    measuredCount_ = 0;
                }
            }
        }
        for (const auto &indexPath : context->invalidatedItemIndexPaths()) {
            cachedItemAttributes_.erase(indexPath);
        }
    }
    CollectionViewLayout::invalidateLayoutWithContext(context);
}

bool CollectionViewFlowLayout::shouldInvalidateLayoutForPreferredLayoutAttributes(
    const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
    const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
) {
    // Cells of an estimating layout whose size changed.
    if (!estimatesSizes() ||
        originalAttributes->representedElementCategory() != CollectionElementCategory::Cell) {
        return false;
    }
    const auto preferred = preferredAttributes->size();
    if (preferred.width <= 0 || preferred.height <= 0) {
        throw std::logic_error(
            "CollectionViewFlowLayout received layout attributes with an empty size from a self-sizing cell"
        );
    }
    const auto original = originalAttributes->size();
    return std::abs(preferred.width - original.width) > 1e-4 ||
           std::abs(preferred.height - original.height) > 1e-4;
}

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewFlowLayout::invalidationContextForPreferredLayoutAttributes(
    const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
    const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
) {
    // The measured size replaces the estimate and the lines are computed again.
    auto context = std::static_pointer_cast<CollectionViewFlowLayoutInvalidationContext>(
        CollectionViewLayout::invalidationContextForPreferredLayoutAttributes(
            preferredAttributes, originalAttributes
        )
    );
    const auto size = preferredAttributes->size();
    const auto indexPath = originalAttributes->indexPath();
    const auto previous = measuredSizes_.find(indexPath);
    if (previous != measuredSizes_.end()) {
        measuredSum_.width -= previous->second.width;
        measuredSum_.height -= previous->second.height;
    } else {
        ++measuredCount_;
    }
    measuredSizes_[indexPath] = size;
    measuredSum_.width += size.width;
    measuredSum_.height += size.height;
    context->retainExistingSizingInfoForEstimates_ = true;
    context->invalidateItemsAtIndexPaths({indexPath});
    return context;
}

} // namespace uiui
