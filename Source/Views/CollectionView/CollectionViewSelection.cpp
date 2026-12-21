//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionView/CollectionView.h"
#include "Source/Views/CollectionView/Internal/CollectionViewState.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include "UiUi/Views/Control/Control.h"
#include <algorithm>
#include <stdexcept>
#include <string>

namespace uiui {

using namespace detail::collectionView;
using namespace detail::collectionView::geometry;

namespace {

std::string describe(const IndexPath &indexPath) {
    return "(" + std::to_string(indexPath.section) + " - " + std::to_string(indexPath.item) + ")";
}

} // namespace

// MARK: - Configuration

void CollectionView::setAllowsSelection(bool allows) {
    if (!allows) {
        if (!editing_) {
            deselectAll(false, false);
        }
        allowsMultipleSelection_ = false;
    }
    allowsSelection_ = allows;
}

void CollectionView::setAllowsMultipleSelection(bool allows) {
    // Turning it off keeps one item.
    if (allows) {
        allowsSelection_ = true;
    } else if (allowsMultipleSelection_ && !editing_ && selectedIndexPaths_.size() > 1) {
        const auto kept = *selectedIndexPaths_.begin();
        const auto others =
            std::vector<IndexPath>(std::next(selectedIndexPaths_.begin()), selectedIndexPaths_.end());
        for (const auto &indexPath : others) {
            deselectItem(indexPath, false, false);
        }
        selectedIndexPaths_ = {kept};
    }
    allowsMultipleSelection_ = allows;
}

void CollectionView::setAllowsSelectionDuringEditing(bool allows) {
    if (!allows) {
        if (editing_) {
            deselectAll(false, false);
        }
        allowsMultipleSelectionDuringEditing_ = false;
    }
    allowsSelectionDuringEditing_ = allows;
}

void CollectionView::setAllowsMultipleSelectionDuringEditing(bool allows) {
    if (allows) {
        allowsSelectionDuringEditing_ = true;
    }
    allowsMultipleSelectionDuringEditing_ = allows;
}

void CollectionView::setEditing(bool editing) {
    // Every change deselects without delegate calls, except entering editing with multiple selection kept
    // in both modes.
    if (editing == editing_) {
        return;
    }
    const bool keepsSelection = editing && allowsMultipleSelection_ &&
                                allowsMultipleSelectionDuringEditing_ && selectedIndexPaths_.size() > 1;
    if (!keepsSelection) {
        deselectAll(false, false);
    }
    editing_ = editing;
    for (const auto &[indexPath, view] : subviewManager_->visibleViews().cells()) {
        std::static_pointer_cast<CollectionViewCell>(view)->setEditing(editing);
    }
}

bool CollectionView::allowsEffectiveSelection() const {
    return editing_ ? allowsSelectionDuringEditing_ : allowsSelection_;
}

bool CollectionView::allowsEffectiveMultipleSelection() const {
    return editing_ ? allowsMultipleSelectionDuringEditing_ : allowsMultipleSelection_;
}

bool CollectionView::canPerformPrimaryAction(const IndexPath &indexPath) {
    const auto observer = delegate();
    if (!observer || !observer->implementsPrimaryAction()) {
        return false;
    }
    if (const auto allowed = observer->canPerformPrimaryActionForItemAtIndexPath(*this, indexPath)) {
        return *allowed;
    }
    return !editing_;
}

bool CollectionView::allowsEffectiveSelectionOrPrimaryAction(const IndexPath &indexPath) {
    return allowsEffectiveSelection() || canPerformPrimaryAction(indexPath);
}

std::vector<IndexPath> CollectionView::indexPathsForSelectedItems() const {
    return {selectedIndexPaths_.begin(), selectedIndexPaths_.end()};
}

void CollectionView::validateSelectionIndexPath(const IndexPath &indexPath) {
    reloadDataIfNeeded();
    if (!collectionViewData_->isIndexPathValid(indexPath)) {
        throw std::out_of_range(
            "Attempted to modify the selection of an out-of-bounds item " + describe(indexPath) +
            " when there are only " + std::to_string(collectionViewData_->numberOfSections()) + " sections"
        );
    }
}

// MARK: - Primitives

void CollectionView::selectItemAtIndexPath(
    const std::optional<IndexPath> &indexPath, bool animated, CollectionViewScrollPosition position
) {
    reloadDataIfNeeded();
    selectItem(indexPath, animated, position, false, false, false);
}

void CollectionView::deselectItemAtIndexPath(const IndexPath &indexPath, bool animated) {
    deselectItem(indexPath, animated, false);
}

void CollectionView::selectItem(
    const std::optional<IndexPath> &indexPath,
    bool animated,
    CollectionViewScrollPosition position,
    bool notifyDelegate,
    bool deselectPrevious,
    bool performPrimaryAction
) {
    const auto lifetime = shared_from_this();
    if (indexPath) {
        validateSelectionIndexPath(*indexPath);
    }
    const bool allows = allowsEffectiveSelection();
    if (allows && !indexPath) {
        deselectAll(animated, notifyDelegate);
        return;
    }
    const auto observer = delegate();
    bool select = allows && indexPath;
    if (select && notifyDelegate && observer && !observer->shouldSelectItemAtIndexPath(*this, *indexPath)) {
        select = false;
    }
    if (select) {
        if (deselectPrevious ||
            (!allowsEffectiveMultipleSelection() &&
             !(selectedIndexPaths_.size() == 1 && *selectedIndexPaths_.begin() == *indexPath))) {
            deselectAll(animated, notifyDelegate);
        }
        selectedIndexPaths_.insert(*indexPath);
        if (const auto cell = cellForItemAtIndexPath(*indexPath)) {
            cell->updateSelected(true, animated);
        } else {
            itemBackgroundChanged(*indexPath);
        }
        if (position != CollectionViewScrollPosition::None) {
            scrollToItemAtIndexPath(*indexPath, position, animated);
        }
        if (notifyDelegate) {
            if (const auto current = delegate()) {
                current->didSelectItemAtIndexPath(*this, *indexPath);
            }
        }
    }
    if (performPrimaryAction && indexPath) {
        if (const auto current = delegate(); current && current->implementsPrimaryAction()) {
            current->performPrimaryActionForItemAtIndexPath(*this, *indexPath);
        }
    }
}

void CollectionView::deselectItem(const IndexPath &indexPath, bool animated, bool notifyDelegate) {
    if (!selectedIndexPaths_.count(indexPath)) {
        return;
    }
    const auto lifetime = shared_from_this();
    const auto observer = delegate();
    if (notifyDelegate && observer && !observer->shouldDeselectItemAtIndexPath(*this, indexPath)) {
        return;
    }
    selectedIndexPaths_.erase(indexPath);
    if (const auto cell = cellForItemAtIndexPath(indexPath)) {
        cell->updateSelected(false, animated);
    } else {
        itemBackgroundChanged(indexPath);
    }
    if (notifyDelegate) {
        if (const auto current = delegate()) {
            current->didDeselectItemAtIndexPath(*this, indexPath);
        }
    }
}

void CollectionView::deselectAll(bool animated, bool notifyDelegate) {
    // ShouldDeselect is not asked for the implicit deselection.
    const auto selected = selectedIndexPaths_;
    for (const auto &indexPath : selected) {
        selectedIndexPaths_.erase(indexPath);
        if (const auto cell = cellForItemAtIndexPath(indexPath)) {
            cell->updateSelected(false, animated);
        } else {
            itemBackgroundChanged(indexPath);
        }
        if (notifyDelegate) {
            if (const auto observer = delegate()) {
                observer->didDeselectItemAtIndexPath(*this, indexPath);
            }
        }
    }
}

bool CollectionView::highlightItem(const IndexPath &indexPath, bool animated, bool notifyDelegate) {
    if (!allowsEffectiveSelectionOrPrimaryAction(indexPath) || highlightedIndexPaths_.count(indexPath)) {
        return false;
    }
    const auto observer = delegate();
    if (notifyDelegate && observer && !observer->shouldHighlightItemAtIndexPath(*this, indexPath)) {
        return false;
    }
    highlightedIndexPaths_.insert(indexPath);
    if (const auto cell = cellForItemAtIndexPath(indexPath)) {
        cell->updateHighlighted(true, animated);
    } else {
        itemBackgroundChanged(indexPath);
    }
    if (notifyDelegate) {
        if (const auto current = delegate()) {
            current->didHighlightItemAtIndexPath(*this, indexPath);
        }
    }
    return true;
}

void CollectionView::unhighlightItem(const IndexPath &indexPath, bool animated, bool notifyDelegate) {
    if (!highlightedIndexPaths_.count(indexPath)) {
        return;
    }
    highlightedIndexPaths_.erase(indexPath);
    if (const auto cell = cellForItemAtIndexPath(indexPath)) {
        cell->updateHighlighted(false, animated);
    } else {
        itemBackgroundChanged(indexPath);
    }
    if (notifyDelegate) {
        if (const auto observer = delegate()) {
            observer->didUnhighlightItemAtIndexPath(*this, indexPath);
        }
    }
}

void CollectionView::unhighlightAllItems() {
    const auto highlighted = highlightedIndexPaths_;
    for (const auto &indexPath : highlighted) {
        unhighlightItem(indexPath, false, true);
    }
}

void CollectionView::cellBackgroundChangedForSelectionOrHighlight(CollectionViewCell &cell) {
    const auto indexPath =
        indexPathForCell(std::static_pointer_cast<CollectionViewCell>(cell.shared_from_this()));
    if (indexPath) {
        itemBackgroundChanged(*indexPath);
    }
}

void CollectionView::cellNeedsConfigurationUpdate(const CollectionViewCell &cell) {
    if (!performingLayout_ && subviewManager_->visibleViews().containsView(&cell)) {
        setNeedsLayout();
    }
}

void CollectionView::itemBackgroundChanged(const IndexPath &indexPath) {
    // Ignored while a batch update runs.
    if (layout_ && updateAnimationCount_ == 0) {
        layout_->cellBackgroundChangedAtIndexPath(indexPath);
    }
}

void CollectionView::userSelectItem(const IndexPath &indexPath) {
    // The unhighlight comes before the selection; a primary action clears the previous selection even in
    // multiple selection.
    const auto cell = cellForItemAtIndexPath(indexPath);
    const bool wasSelected = cell ? cell->isSelected() : selectedIndexPaths_.count(indexPath) != 0;
    const bool primary = canPerformPrimaryAction(indexPath);
    unhighlightItem(indexPath, primary, true);
    if (!primary && allowsEffectiveMultipleSelection() && wasSelected) {
        deselectItem(indexPath, false, true);
        return;
    }
    selectItem(indexPath, false, CollectionViewScrollPosition::None, true, primary, primary);
}

// MARK: - Touches

std::optional<IndexPath>
CollectionView::selectableIndexPathForItemContainingHitView(const std::shared_ptr<View> &view) const {
    // Touching a control that tracks the touch never selects.
    for (auto current = view; current; current = current->superview()) {
        if (current.get() == this) {
            return std::nullopt;
        }
        if (const auto control = std::dynamic_pointer_cast<Control>(current);
            control && control->isTracking()) {
            return std::nullopt;
        }
        if (const auto cell = std::dynamic_pointer_cast<CollectionViewCell>(current)) {
            return indexPathForCell(cell);
        }
    }
    return std::nullopt;
}

void CollectionView::touchesBegan(const Touches &touches, const Event &event) {
    const auto lifetime = shared_from_this();
    if (currentTouch_) {
        const auto phase = currentTouch_->phase();
        if (phase != TouchPhase::Ended && phase != TouchPhase::Cancelled) {
            ScrollView::touchesBegan(touches, event);
            return;
        }
        cancelTouches();
    }
    const auto touch = touches.empty() ? nullptr : touches.front();
    currentTouch_ = touch;
    if (touch && !pendingSelectionIndexPath_) {
        if (const auto indexPath = selectableIndexPathForItemContainingHitView(touch->view())) {
            if (allowsEffectiveSelectionOrPrimaryAction(*indexPath)) {
                pendingSelectionIndexPath_ = indexPath;
                if (isDragging() || !highlightItem(*indexPath, false, true)) {
                    pendingSelectionIndexPath_.reset();
                }
            }
        } else if (!allowsEffectiveMultipleSelection()) {
            unhighlightAllItems();
        }
    }
    ScrollView::touchesBegan(touches, event);
}

void CollectionView::touchesMoved(const Touches &touches, const Event &) {
    // Leaving the cell unhighlights it, coming back highlights it again; nothing is cancelled.
    if (!currentTouch_ || !pendingSelectionIndexPath_ ||
        std::find(touches.begin(), touches.end(), currentTouch_) == touches.end()) {
        return;
    }
    const auto cell = cellForItemAtIndexPath(*pendingSelectionIndexPath_);
    if (!cell) {
        return;
    }
    const auto location = currentTouch_->locationInView(cell);
    const bool inside = location && contains(cell->bounds(), *location);
    if (inside && !cell->isHighlighted()) {
        highlightItem(*pendingSelectionIndexPath_, false, true);
    } else if (!inside && cell->isHighlighted()) {
        unhighlightItem(*pendingSelectionIndexPath_, false, true);
    }
}

void CollectionView::touchesEnded(const Touches &touches, const Event &event) {
    const auto touch = currentTouch_;
    if (!touch || std::find(touches.begin(), touches.end(), touch) == touches.end()) {
        return;
    }
    const auto lifetime = shared_from_this();
    currentTouch_.reset();
    ScrollView::touchesEnded(touches, event);
    auto pending = pendingSelectionIndexPath_;
    bool select = pending && !isDragging();
    if (select) {
        if (const auto cell = cellForItemAtIndexPath(*pending)) {
            const auto location = touch->locationInView(cell);
            select = location && contains(cell->bounds(), *location);
        }
    }
    if (select) {
        const auto hitView = touch->view();
        select = (!hitView || selectableIndexPathForItemContainingHitView(hitView)) &&
                 allowsEffectiveSelectionOrPrimaryAction(*pending);
    }
    if (select) {
        userSelectItem(*pending);
        pendingSelectionIndexPath_.reset();
    }
    if (pendingSelectionIndexPath_) {
        const auto indexPath = *pendingSelectionIndexPath_;
        pendingSelectionIndexPath_.reset();
        unhighlightItem(indexPath, false, true);
    }
    for (const auto &indexPath : selectedIndexPaths_) {
        if (const auto cell = cellForItemAtIndexPath(indexPath); cell && !cell->isSelected()) {
            cell->updateSelected(true, false);
        }
    }
}

void CollectionView::touchesCancelled(const Touches &touches, const Event &event) {
    if (!currentTouch_ || std::find(touches.begin(), touches.end(), currentTouch_) == touches.end()) {
        return;
    }
    ScrollView::touchesCancelled(touches, event);
    cancelTouches();
}

void CollectionView::cancelTouches() {
    currentTouch_.reset();
    if (pendingSelectionIndexPath_) {
        const auto indexPath = *pendingSelectionIndexPath_;
        pendingSelectionIndexPath_.reset();
        unhighlightItem(indexPath, false, true);
    }
}

// MARK: - Scrolling to items

void CollectionView::scrollToItemAtIndexPath(
    const IndexPath &indexPath, CollectionViewScrollPosition position, bool animated
) {
    const auto lifetime = shared_from_this();
    reloadDataIfNeeded();
    attachLayoutIfNeeded();
    collectionViewData_->prepareToLoadData();
    setContentOffset(contentOffsetForScrollingToItem(indexPath, position), animated);
}

ipr::Point CollectionView::contentOffsetForScrollingToItem(
    const IndexPath &indexPath, CollectionViewScrollPosition position
) {
    const unsigned value = static_cast<unsigned>(position);
    const auto countBits = [](unsigned bits) {
        return static_cast<int>((bits & 1) != 0) + static_cast<int>((bits & 2) != 0) +
               static_cast<int>((bits & 4) != 0);
    };
    if (countBits(value & 7) > 1) {
        throw std::invalid_argument(
            "attempt to use a scroll position with multiple vertical positioning styles"
        );
    }
    if (countBits((value >> 3) & 7) > 1) {
        throw std::invalid_argument(
            "attempt to use a scroll position with multiple horizontal positioning styles"
        );
    }
    if (indexPath.section >= collectionViewData_->numberOfSections() ||
        (indexPath.item != IndexPath::NotFound &&
         indexPath.item >= collectionViewData_->numberOfItemsInSection(indexPath.section))) {
        throw std::out_of_range(
            "Attempted to scroll the collection view to an out-of-bounds item " + describe(indexPath) +
            " when there are only " + std::to_string(collectionViewData_->numberOfSections()) + " sections"
        );
    }
    const auto attributes = collectionViewData_->layoutAttributesForItemAtIndexPath(indexPath);
    if (!attributes) {
        return contentOffset();
    }
    const auto frame = attributes->frame();
    const auto current = bounds();
    const auto inset = adjustedContentInset();
    const double insetTop = std::max(0.0, inset.top_);
    const double insetLeft = std::max(0.0, inset.left_);
    const double insetBottom = std::max(0.0, inset.bottom_);
    const double insetRight = std::max(0.0, inset.right_);
    const ipr::Rect visible{
        current.origin.x + insetLeft,
        current.origin.y + insetTop,
        current.size.width - insetLeft - insetRight,
        current.size.height - insetTop - insetBottom,
    };
    ipr::Point proposed = visible.origin;
    using Position = CollectionViewScrollPosition;
    const bool vertical = (value & 7) != 0;
    const bool horizontal = ((value >> 3) & 7) != 0;
    if (position == Position::None) {
        if (!contains(visible, frame)) {
            const auto minimal = [](double start,
                                    double end,
                                    double visibleStart,
                                    double visibleEnd,
                                    double length,
                                    double proposed) {
                if (start < visibleStart) {
                    return start;
                }
                if (end > visibleEnd) {
                    const double trailing = end - length;
                    return start < trailing ? start : trailing;
                }
                return proposed;
            };
            proposed.y = minimal(
                minY(frame), maxY(frame), minY(visible), maxY(visible), visible.size.height, proposed.y
            );
            proposed.x = minimal(
                minX(frame), maxX(frame), minX(visible), maxX(visible), visible.size.width, proposed.x
            );
        }
    } else {
        if (vertical) {
            if (contains(position, Position::Top)) {
                proposed.y = minY(frame);
            } else if (contains(position, Position::CenteredVertically)) {
                proposed.y = midY(frame) - visible.size.height * 0.5;
            } else {
                proposed.y = maxY(frame) - visible.size.height;
            }
        }
        if (horizontal) {
            if (contains(position, Position::Left)) {
                proposed.x = minX(frame);
            } else if (contains(position, Position::CenteredHorizontally)) {
                proposed.x = midX(frame) - visible.size.width * 0.5;
            } else {
                proposed.x = maxX(frame) - visible.size.width;
            }
        }
    }
    ipr::Point offset{proposed.x - insetLeft, proposed.y - insetTop};
    // _clampedContentOffset:forScrollableAreaGivenContentSize:inScrollView:.
    const auto content = collectionViewData_->collectionViewContentRect().size;
    if (std::abs(content.width * content.height) >= std::numeric_limits<double>::epsilon()) {
        const auto minimum = minimumContentOffset();
        const double maximumX = std::max(minimum.x, content.width + inset.right_ - current.size.width);
        const double maximumY = std::max(minimum.y, content.height + inset.bottom_ - current.size.height);
        offset.x = std::max(std::min(offset.x, maximumX), minimum.x);
        offset.y = std::max(std::min(offset.y, maximumY), minimum.y);
    }
    return offset;
}

} // namespace uiui
