//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionView/CollectionView.h"
#include "Source/Views/CollectionView/Internal/CollectionViewContextMenuInteraction/CollectionViewContextMenuInteraction.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionViewCompositionalLayout.h"
#include "Source/Views/CollectionViewList/Internal/SwipeActionController/SwipeActionController.h"
#include "Source/Animation/ViewAnimation/Internal/ViewAnimationState.h"
#include "Source/Views/CollectionView/Internal/CollectionViewState.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include "Source/Views/CollectionView/Internal/OrthogonalScrollerSectionController.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace uiui {

using namespace detail::collectionView;
using namespace detail::collectionView::geometry;

namespace {

std::string describe(const IndexPath &indexPath) {
    return "(" + std::to_string(indexPath.section) + " - " + std::to_string(indexPath.item) + ")";
}

std::string supplementaryRegistrationKey(const std::string &kind, const std::string &identifier) {
    return kind + "/" + identifier;
}

const std::string &reuseQueueKind(const CollectionReusableView &view, const std::string &elementKind) {
    return elementKind.empty() || !view.layoutAttributes() ||
                   view.layoutAttributes()->representedElementCategory() == CollectionElementCategory::Cell
               ? CollectionElementKindCell
               : elementKind;
}

thread_local const CollectionView *requestingView = nullptr;

// Marks the collection view whose data source provides a view for the duration of the request.
class RequestScope {
    public:
    explicit RequestScope(const CollectionView *view, bool &flag)
        : previousView_(std::exchange(requestingView, view)), flag_(flag),
          previousFlag_(std::exchange(flag, true)) {}

    ~RequestScope() {
        requestingView = previousView_;
        flag_ = previousFlag_;
    }

    RequestScope(const RequestScope &) = delete;

    RequestScope &operator=(const RequestScope &) = delete;

    private:
    const CollectionView *previousView_;
    bool &flag_;
    bool previousFlag_;
};

} // namespace

std::shared_ptr<CollectionReusableView> CollectionViewDataSource::viewForSupplementaryElementOfKind(
    CollectionView &, const std::string &, const IndexPath &
) {
    return nullptr;
}

std::string CollectionView::makeRegistrationIdentifier() {
    static std::atomic<uint64_t> counter{0};
    return "CollectionViewRegistration-" + std::to_string(++counter);
}

const CollectionView *CollectionView::requestingCollectionView() {
    return requestingView;
}

CollectionView::CollectionView(std::shared_ptr<CollectionViewLayout> layout)
    : layout_(std::move(layout)), subviewManager_(std::make_unique<SubviewManager>()),
      prefetch_(std::make_unique<PrefetchState>()) {
    if (!layout_) {
        throw std::invalid_argument("CollectionView must be initialized with a non-null layout parameter");
    }
    layer()->setName("CollectionView");
    collectionViewData_ = std::make_unique<CollectionViewData>(*this, layout_);
    updateFlipsHorizontalAxisForView(*this);
}

CollectionView::~CollectionView() {
    if (layout_ && layout_->collectionView_.expired()) {
        layout_->collectionView_.reset();
    }
}

void CollectionView::attachLayoutIfNeeded() {
    if (!layout_ || !layout_->collectionView_.expired() || weak_from_this().expired()) {
        return;
    }
    layout_->setCollectionView(shared_from_this());
}

// MARK: - Data source and delegate

void CollectionView::setDataSource(const std::shared_ptr<CollectionViewDataSource> &dataSource) {
    if (dataSource_.lock() == dataSource) {
        return;
    }
    dataSource_ = dataSource;
    needsReload_ = true;
    selectedIndexPaths_.clear();
    highlightedIndexPaths_.clear();
    pendingSelectionIndexPath_.reset();
    setNeedsVisibleCellsUpdate(true, true);
}

std::shared_ptr<CollectionViewDelegate> CollectionView::delegate() const {
    return std::dynamic_pointer_cast<CollectionViewDelegate>(ScrollView::delegate());
}

void CollectionView::setDelegate(const std::shared_ptr<CollectionViewDelegate> &delegate) {
    if (contextMenuInteraction_ && this->delegate() != delegate) {
        contextMenuInteraction_->dismissMenu();
        removeInteraction(contextMenuInteraction_);
        contextMenuInteraction_.reset();
    }
    ScrollView::setDelegate(delegate);
    if (delegate && delegate->implementsContextMenuConfiguration() && !contextMenuInteraction_) {
        contextMenuInteraction_ =
            std::make_shared<detail::collectionView::CollectionViewContextMenuInteraction>();
        addInteraction(contextMenuInteraction_);
    }
}

void CollectionView::setPrefetchDataSource(
    const std::shared_ptr<CollectionViewDataSourcePrefetching> &prefetchDataSource
) {
    prefetchDataSource_ = prefetchDataSource;
}

void CollectionView::setPrefetchingEnabled(bool enabled) {
    if (enabled == prefetchingEnabled_) {
        return;
    }
    prefetchingEnabled_ = enabled;
    if (!enabled) {
        resetPrefetchState();
    }
}

// MARK: - Registration and dequeue

void CollectionView::registerCell(const std::string &reuseIdentifier, CellFactory factory) {
    if (reuseIdentifier.empty()) {
        throw std::invalid_argument("must pass a valid reuse identifier to CollectionView::registerCell");
    }
    if (!factory) {
        cellRegistrations_.erase(reuseIdentifier);
        return;
    }
    cellRegistrations_[reuseIdentifier].cellFactory_ = std::move(factory);
}

void CollectionView::registerSupplementaryView(
    const std::string &elementKind, const std::string &reuseIdentifier, ReusableViewFactory factory
) {
    if (elementKind.empty()) {
        throw std::invalid_argument(
            "must pass a valid element kind to CollectionView::registerSupplementaryView"
        );
    }
    if (reuseIdentifier.empty()) {
        throw std::invalid_argument(
            "must pass a valid reuse identifier to CollectionView::registerSupplementaryView"
        );
    }
    const auto key = supplementaryRegistrationKey(elementKind, reuseIdentifier);
    if (!factory) {
        supplementaryRegistrations_.erase(key);
        return;
    }
    supplementaryRegistrations_[key].viewFactory_ = std::move(factory);
}

std::shared_ptr<CollectionViewCell>
CollectionView::dequeueReusableCell(const std::string &reuseIdentifier, const IndexPath &indexPath) {
    if (reuseIdentifier.empty()) {
        throw std::invalid_argument(
            "must pass a valid reuse identifier to CollectionView::dequeueReusableCell"
        );
    }
    return std::static_pointer_cast<CollectionViewCell>(dequeueReusableView(
        CollectionElementCategory::Cell, CollectionElementKindCell, reuseIdentifier, indexPath
    ));
}

std::shared_ptr<CollectionReusableView> CollectionView::dequeueReusableSupplementaryView(
    const std::string &elementKind, const std::string &reuseIdentifier, const IndexPath &indexPath
) {
    if (elementKind.empty()) {
        throw std::invalid_argument(
            "must pass a valid element kind to CollectionView::dequeueReusableSupplementaryView"
        );
    }
    if (reuseIdentifier.empty()) {
        throw std::invalid_argument(
            "must pass a valid reuse identifier to CollectionView::dequeueReusableSupplementaryView"
        );
    }
    return dequeueReusableView(
        CollectionElementCategory::SupplementaryView, elementKind, reuseIdentifier, indexPath
    );
}

std::shared_ptr<CollectionReusableView> CollectionView::dequeueReusableView(
    CollectionElementCategory category,
    const std::string &kind,
    const std::string &identifier,
    const IndexPath &indexPath
) {
    attachLayoutIfNeeded();
    std::shared_ptr<CollectionViewLayoutAttributes> attributes;
    switch (category) {
        case CollectionElementCategory::Cell:
            attributes = collectionViewData_->layoutAttributesForItemAtIndexPath(
                interactiveMovement_ ? interactiveMovement_->presentationIndexPath(indexPath) : indexPath
            );
            break;
        case CollectionElementCategory::SupplementaryView:
            attributes = collectionViewData_->layoutAttributesForSupplementaryElementOfKind(kind, indexPath);
            break;
        case CollectionElementCategory::DecorationView:
            attributes = collectionViewData_->layoutAttributesForDecorationViewOfKind(kind, indexPath);
            break;
    }
    if (category == CollectionElementCategory::Cell && cellBeingReconfigured_) {
        if (cellBeingReconfigured_->reuseIdentifier() != identifier) {
            throw std::logic_error(
                "Attempted to dequeue a cell for a different registration or reuse identifier than the "
                "existing cell "
                "when reconfiguring an item, which is not allowed. You must dequeue a cell using the same "
                "registration "
                "or reuse identifier that was used to dequeue the cell originally to obtain the existing "
                "cell."
            );
        }
        if (indexPath != *indexPathBeingReconfigured_) {
            throw std::logic_error(
                "Attempted to dequeue a cell for a different index path than the index path being "
                "reconfigured, which "
                "is not allowed. You must dequeue a cell for the same index path that is being reconfigured "
                "to obtain "
                "the existing cell."
            );
        }
        return cellBeingReconfigured_;
    }
    const auto &queueKind = category == CollectionElementCategory::Cell ? CollectionElementKindCell : kind;
    auto view = subviewManager_->dequeueReusableView(queueKind, identifier);
    if (view) {
        View::performWithoutAnimation([&] {
            view->hasBeenReused_ = true;
            view->preferredAttributesValid_ = false;
            view->constrainsWidth_ = false;
            view->constrainsHeight_ = false;
            view->displayed_ = false;
            view->prepareForReuse();
            if (view->hiddenForReuse_) {
                view->hiddenForReuse_ = false;
                view->setHidden(false);
            }
        });
    } else {
        switch (category) {
            case CollectionElementCategory::Cell: {
                const auto found = cellRegistrations_.find(identifier);
                if (found != cellRegistrations_.end()) {
                    View::performWithoutAnimation([&] { view = found->second.cellFactory_(); });
                }
                break;
            }
            case CollectionElementCategory::SupplementaryView: {
                const auto found =
                    supplementaryRegistrations_.find(supplementaryRegistrationKey(kind, identifier));
                if (found != supplementaryRegistrations_.end()) {
                    View::performWithoutAnimation([&] { view = found->second.viewFactory_(); });
                }
                break;
            }
            case CollectionElementCategory::DecorationView:
                View::performWithoutAnimation([&] { view = layout_->makeDecorationView(kind); });
                if (!view) {
                    return nullptr;
                }
                break;
        }
        if (!view) {
            throw std::logic_error(
                "could not dequeue a view of kind: " + queueKind + " with identifier " + identifier +
                " - must register a factory or class for the identifier"
            );
        }
        if (attributes) {
            const auto frame = attributes->frame();
            const auto size = attributes->size();
            View::performWithoutAnimation([&] {
                view->setFrame({frame.origin.x, frame.origin.y, size.width, size.height});
            });
        }
        view->reuseIdentifier_ = identifier;
        view->elementKind_ = category == CollectionElementCategory::Cell ? std::string() : kind;
        view->collectionView_ = std::static_pointer_cast<CollectionView>(View::shared_from_this());
        view->dequeued_ = true;
    }
    if (attributes) {
        View::performWithoutAnimation([&] {
            applyLayoutAttributes(attributes, view, true, true);
            if (category == CollectionElementCategory::Cell) {
                const auto cell = std::static_pointer_cast<CollectionViewCell>(view);
                cell->setSelected(selectedIndexPaths_.count(indexPath) != 0);
                cell->setHighlighted(highlightedIndexPaths_.count(indexPath) != 0);
            }
        });
    }
    subviewManager_->dequeuedViews().insert(view);
    updateFlipsHorizontalAxisForView(*view);
    return view;
}

// MARK: - Applying attributes and subview order

void CollectionView::applyLayoutAttributes(
    const std::shared_ptr<CollectionViewLayoutAttributes> &attributes,
    const std::shared_ptr<CollectionReusableView> &view,
    bool addingControlledSubview,
    bool forced
) {
    if (!view || !attributes) {
        return;
    }
    if (addingControlledSubview) {
        addControlledSubview(view, *attributes, forced);
    }
    view->setLayoutAttributes(attributes, false);
}

void CollectionView::updateOrthogonalScrollViews() {
    if (!layout_->hasOrthogonalScrollingSections()) {
        if (orthogonalScrollerController_) {
            orthogonalScrollerController_->removeAllScrollViews();
            orthogonalScrollerController_.reset();
        }
        return;
    }
    if (!orthogonalScrollerController_) {
        orthogonalScrollerController_ = std::make_shared<detail::OrthogonalScrollerSectionController>(*this);
    }
    orthogonalScrollerController_->layoutScrollViews();
}

std::shared_ptr<View>
CollectionView::controlledSubviewParent(const CollectionViewLayoutAttributes &attributes) {
    // promiseItemParentScrollViewForLayoutAttributes: elements of orthogonal sections live in the
    // section's scroll view.
    if (orthogonalScrollerController_ &&
        orthogonalScrollerController_->isElementInOrthogonalSection(attributes)) {
        if (auto scrollView =
                orthogonalScrollerController_->scrollViewForSection(attributes.indexPath().section, true)) {
            return scrollView;
        }
    }
    return shared_from_this();
}

void CollectionView::addControlledSubview(
    const std::shared_ptr<CollectionReusableView> &view,
    const CollectionViewLayoutAttributes &attributes,
    bool forced
) {
    // Controlled subviews are ordered by zIndex, the most recently added view on top of its zIndex; other
    // subviews keep their positions.
    const long zIndex = attributes.zIndex();
    const auto parent = controlledSubviewParent(attributes);
    const bool attached = view->superview() == parent;
    if (!forced && attached && view->controlledZIndex_ == zIndex) {
        // A view already in place still mirrors for the layout.
        updateFlipsHorizontalAxisForView(*view);
        return;
    }
    auto children = parent->subviews();
    std::erase(children, view);
    std::optional<size_t> firstAbove;
    std::optional<size_t> lastAtOrBelow;
    for (size_t index = 0; index < children.size(); ++index) {
        const auto *reusable = dynamic_cast<const CollectionReusableView *>(children[index].get());
        if (!reusable || !reusable->controlledZIndex_) {
            continue;
        }
        if (*reusable->controlledZIndex_ > zIndex) {
            firstAbove = index;
            break;
        }
        lastAtOrBelow = index;
    }
    // With no controlled view to follow, the view goes to the back (above the collection view's
    // background view), so subviews the app or a navigation controller added stay on top.
    size_t back = 0;
    if (parent.get() == this && backgroundView_) {
        const auto found = std::find(children.begin(), children.end(), backgroundView_);
        if (found != children.end()) {
            back = static_cast<size_t>(found - children.begin()) + 1;
        }
    }
    size_t position = firstAbove ? *firstAbove : lastAtOrBelow ? *lastAtOrBelow + 1 : back;
    // _placeView:belowOrthogonalScrollViewForSection: backgrounds stay under the orthogonal sections.
    if (parent.get() == this && zIndex <= 0 && orthogonalScrollerController_ &&
        attributes.representedElementCategory() == CollectionElementCategory::DecorationView) {
        for (size_t index = 0; index < children.size(); ++index) {
            if (orthogonalScrollerController_->isScrollView(children[index].get())) {
                position = std::min(position, index);
                break;
            }
        }
    }
    view->controlledZIndex_ = zIndex;
    parent->insertSubview(view, position);
    updateFlipsHorizontalAxisForView(*view);
}

// MARK: - Reuse

void CollectionView::enqueueViewForReuse(const std::shared_ptr<CollectionReusableView> &view) {
    // A queued view stays a hidden subview; a view the full queue rejects leaves the hierarchy.
    const auto size = bounds().size;
    const auto &kind = reuseQueueKind(*view, view->elementKind_);
    if (subviewManager_->enqueueViewForReuse(view, kind, size.width * size.height)) {
        view->hiddenForReuse_ = true;
        View::performWithoutAnimation([&] { view->setHidden(true); });
    } else {
        view->controlledZIndex_.reset();
        view->removeFromSuperview();
    }
}

bool CollectionView::reuseCell(const std::shared_ptr<CollectionViewCell> &cell, bool notifyDidEndDisplaying) {
    if (cell->beingReused_ || cell->updateAnimationCount_ > 0) {
        return true;
    }
    if (interactiveMovement_ && interactiveMovement_->cell == cell) {
        return false;
    }
    if (swipeActions_ && swipeActions_->cell() == cell) {
        swipeActions_->reset();
    }
    cell->beingReused_ = true;
    if (contextMenuInteraction_) {
        contextMenuInteraction_->cellWillBeReused(cell);
    }
    enqueueViewForReuse(cell);
    if (notifyDidEndDisplaying) {
        this->notifyDidEndDisplaying(cell);
    }
    cell->beingReused_ = false;
    return true;
}

void CollectionView::reuseSupplementaryView(const std::shared_ptr<CollectionReusableView> &view) {
    if (view->updateAnimationCount_ > 0) {
        throw std::logic_error(
            "CollectionView attempted to reuse a supplementary view that is in an update animation"
        );
    }
    enqueueViewForReuse(view);
    notifyDidEndDisplaying(view);
}

void CollectionView::reuseView(
    const std::shared_ptr<CollectionReusableView> &view, bool notifyDidEndDisplaying
) {
    const auto &attributes = view->layoutAttributes();
    if (attributes && attributes->representedElementCategory() == CollectionElementCategory::Cell) {
        reuseCell(std::static_pointer_cast<CollectionViewCell>(view), notifyDidEndDisplaying);
    } else {
        reuseSupplementaryView(view);
    }
}

void CollectionView::cacheOrReuseCell(
    const std::shared_ptr<CollectionViewCell> &cell, const IndexPath &indexPath
) {
    if (subviewManager_->isViewInReuseQueue(cell.get()) ||
        subviewManager_->visibleViews().containsView(cell.get())) {
        return;
    }
    if (prefetchingAllowed() && collectionViewData_->isIndexPathValid(indexPath) &&
        !(interactiveMovement_ && interactiveMovement_->cell == cell) &&
        !prefetch_->cacheItems.count(indexPath)) {
        auto &item = prefetch_->cacheItems[indexPath];
        item.attributes = cell->layoutAttributes_;
        item.cell = cell;
        cell->preferredAttributesValid_ = false;
        cell->hiddenForReuse_ = true;
        View::performWithoutAnimation([&] { cell->setHidden(true); });
        notifyDidEndDisplaying(cell);
        return;
    }
    if (!reuseCell(cell, true) && cell->superview()) {
        subviewManager_->visibleViews().setView(cell, CollectionElementCategory::Cell, {}, indexPath);
    }
}

void CollectionView::purgeReuseQueues() {
    resetPrefetchState();
    for (const auto &view : subviewManager_->takeAllQueuedViews()) {
        view->controlledZIndex_.reset();
        view->removeFromSuperview();
    }
}

void CollectionView::notifyWillDisplay(
    const std::shared_ptr<CollectionReusableView> &view, CollectionElementCategory category
) {
    // _notifyWillDisplayCellIfNeeded:forIndexPath:.
    if (view->displayed_ || !view->layoutAttributes()) {
        return;
    }
    const auto indexPath = view->layoutAttributes()->indexPath();
    if (category == CollectionElementCategory::Cell) {
        if (const auto observer = delegate()) {
            observer->willDisplayCell(*this, static_cast<CollectionViewCell &>(*view), indexPath);
        }
    } else if (category == CollectionElementCategory::SupplementaryView) {
        if (const auto observer = delegate()) {
            observer->willDisplaySupplementaryView(*this, *view, view->elementKind_, indexPath);
        }
    }
    view->displayed_ = true;
}

void CollectionView::notifyDidEndDisplaying(const std::shared_ptr<CollectionReusableView> &view) {
    // _notifyDidEndDisplayingCellIfNeeded:forIndexPath:.
    if (!view->displayed_ || !view->layoutAttributes()) {
        return;
    }
    view->displayed_ = false;
    const auto &attributes = *view->layoutAttributes();
    const auto observer = delegate();
    if (!observer) {
        return;
    }
    switch (attributes.representedElementCategory()) {
        case CollectionElementCategory::Cell:
            observer->didEndDisplayingCell(
                *this, static_cast<CollectionViewCell &>(*view), attributes.indexPath()
            );
            break;
        case CollectionElementCategory::SupplementaryView:
            observer->didEndDisplayingSupplementaryView(
                *this, *view, view->elementKind_, attributes.indexPath()
            );
            break;
        case CollectionElementCategory::DecorationView:
            break;
    }
}

// MARK: - Creating views

void CollectionView::configureCellForDisplay(
    const std::shared_ptr<CollectionViewCell> &cell, const IndexPath &indexPath
) {
    View::performWithoutAnimation([&] {
        const bool selected = selectedIndexPaths_.count(indexPath) != 0;
        const bool highlighted = highlightedIndexPaths_.count(indexPath) != 0;
        if (cell->isSelected() != selected) {
            cell->updateSelected(selected, false);
        }
        if (cell->isHighlighted() != highlighted) {
            cell->updateHighlighted(highlighted, false);
        }
        cell->setEditing(editing_);
        // The block gives the cell the collection view's semantic content attribute and mirrors it for the
        // layout.
        cell->setSemanticContentAttribute(semanticContentAttribute());
        updateFlipsHorizontalAxisForView(*cell);
    });
}

void CollectionView::configureSupplementaryViewForDisplay(
    const std::shared_ptr<CollectionReusableView> &view
) {
    View::performWithoutAnimation([&] {
        view->setSemanticContentAttribute(semanticContentAttribute());
        updateFlipsHorizontalAxisForView(*view);
    });
}

void CollectionView::updateFlipsHorizontalAxisForView(View &view) const {
    if (!layout_) {
        return;
    }
    if (view.effectiveUserInterfaceLayoutDirection() != layout_->developmentLayoutDirection()) {
        view.setFlipsHorizontalAxis(layout_->wantsRightToLeftHorizontalMirroringIfNeeded());
    } else if (view.flipsHorizontalAxis()) {
        view.setFlipsHorizontalAxis(false);
    }
}

void CollectionView::layoutDirectionTraitDidChange() {
    updateFlipsHorizontalAxisForView(*this);
}

void CollectionView::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    const auto previous = semanticContentAttribute();
    ScrollView::setSemanticContentAttribute(attribute);
    if (previous == attribute) {
        return;
    }
    subviewManager_->visibleViews().enumerate(
        [&](CollectionElementCategory, const std::string &, const IndexPath &, const auto &view) {
            view->setSemanticContentAttribute(attribute);
        }
    );
    updateFlipsHorizontalAxisForView(*this);
    if (backgroundView_) {
        updateFlipsHorizontalAxisForView(*backgroundView_);
    }
    reloadData();
}

std::shared_ptr<CollectionViewCell> CollectionView::createPreparedCell(
    const IndexPath &indexPath, const std::shared_ptr<CollectionViewLayoutAttributes> &attributes, bool notify
) {
    const auto source = dataSource();
    if (!source) {
        throw std::logic_error("CollectionView dataSource is not set");
    }
    if (!attributes || attributes->representedElementCategory() != CollectionElementCategory::Cell) {
        throw std::logic_error(
            "CollectionView internal bug: Attempting to create a cell with invalid attributes. Index "
            "Path: " +
            describe(indexPath)
        );
    }
    if (cellBeingReconfigured_) {
        throw std::logic_error(
            "Performing side effects on CollectionView that cause a new cell to be requested while an "
            "existing item "
            "is being reconfigured is not allowed."
        );
    }
    std::shared_ptr<CollectionViewCell> cell;
    {
        const RequestScope scope(this, requestingCellOrSupplementary_);
        cell = source->cellForItemAtIndexPath(*this, dataSourceIndexPathForPresentationIndexPath(indexPath));
    }
    const std::string suffix =
        " Cells must be retrieved by calling dequeueConfiguredReusableCell or dequeueReusableCell. "
        "Index path: " +
        describe(indexPath);
    if (!cell) {
        throw std::logic_error(
            "The collection view's data source returned null when asked to provide a cell for an item. Index "
            "path: " +
            describe(indexPath)
        );
    }
    if (cell->reuseIdentifier().empty()) {
        throw std::logic_error(
            "The collection view's data source returned a cell without a reuseIdentifier." + suffix
        );
    }
    if (!cell->dequeued_) {
        throw std::logic_error(
            "The collection view's data source returned a cell that was not dequeued from the collection "
            "view using a "
            "cell registration or reuse identifier." +
            suffix
        );
    }
    if (!cell->superview()) {
        throw std::logic_error(
            "The collection view's data source returned a cell that is not in the view hierarchy." + suffix
        );
    }
    if (subviewManager_->isViewInReuseQueue(cell.get())) {
        throw std::logic_error(
            "The collection view's data source returned a cell that is in the reuse queue." + suffix
        );
    }
    if (cell->hiddenForReuse_) {
        cell->hiddenForReuse_ = false;
        View::performWithoutAnimation([&] { cell->setHidden(false); });
    }
    configureCellForDisplay(cell, indexPath);
    View::performWithoutAnimation([&] {
        cell->updateConfigurationIfNeeded();
        checkForPreferredAttributes(cell, attributes);
        applyLayoutAttributes(attributes, cell);
        cell->updateConfigurationIfNeeded();
    });
    subviewManager_->dequeuedViews().erase(cell);
    if (notify) {
        notifyWillDisplay(cell, CollectionElementCategory::Cell);
    }
    return cell;
}

std::shared_ptr<CollectionReusableView> CollectionView::createPreparedSupplementaryView(
    const std::shared_ptr<CollectionViewLayoutAttributes> &attributes
) {
    const auto source = dataSource();
    if (!source) {
        throw std::logic_error("CollectionView dataSource is not set");
    }
    const auto &kind = attributes->representedElementKind();
    const auto indexPath = attributes->indexPath();
    std::shared_ptr<CollectionReusableView> view;
    {
        const RequestScope scope(this, requestingCellOrSupplementary_);
        view = source->viewForSupplementaryElementOfKind(*this, kind, indexPath);
    }
    const std::string suffix =
        " Supplementary views must be retrieved by calling dequeueConfiguredReusableSupplementary or "
        "dequeueReusableSupplementaryView. Element kind: " +
        kind + "; index path: " + describe(indexPath);
    if (!view) {
        throw std::logic_error(
            "The collection view's data source returned null when asked to provide a supplementary view. "
            "Element kind: " +
            kind + "; index path: " + describe(indexPath)
        );
    }
    if (!view->dequeued_) {
        throw std::logic_error(
            "The collection view's data source returned a supplementary view that was not dequeued from the "
            "collection "
            "view using a supplementary registration or reuse identifier." +
            suffix
        );
    }
    if (view->elementKind_ != kind) {
        throw std::logic_error(
            "The collection view's data source returned a supplementary view with an unexpected element "
            "kind. "
            "Requested element kind: " +
            kind + "; supplementary view element kind: " + view->elementKind_
        );
    }
    if (!view->superview()) {
        throw std::logic_error(
            "The collection view's data source returned a supplementary view that is not in the view "
            "hierarchy." +
            suffix
        );
    }
    if (subviewManager_->isViewInReuseQueue(view.get())) {
        throw std::logic_error(
            "The collection view's data source returned a supplementary view that is in the reuse queue." +
            suffix
        );
    }
    configureSupplementaryViewForDisplay(view);
    View::performWithoutAnimation([&] {
        checkForPreferredAttributes(view, attributes);
        applyLayoutAttributes(attributes, view);
    });
    subviewManager_->dequeuedViews().erase(view);
    notifyWillDisplay(view, CollectionElementCategory::SupplementaryView);
    return view;
}

std::shared_ptr<CollectionReusableView>
CollectionView::createDecorationView(const std::shared_ptr<CollectionViewLayoutAttributes> &attributes) {
    // Decoration views never reach the data source (_decorationViewForLayoutAttributes:).
    const auto &kind = attributes->representedElementKind();
    auto view =
        dequeueReusableView(CollectionElementCategory::DecorationView, kind, kind, attributes->indexPath());
    if (!view) {
        throw std::logic_error(
            "could not dequeue a view of kind: " + kind + " with identifier " + kind +
            " - must register a class for the decoration view kind on the layout"
        );
    }
    View::performWithoutAnimation([&] { applyLayoutAttributes(attributes, view); });
    subviewManager_->dequeuedViews().erase(view);
    return view;
}

std::shared_ptr<CollectionReusableView>
CollectionView::createView(const std::shared_ptr<CollectionViewLayoutAttributes> &attributes) {
    switch (attributes->representedElementCategory()) {
        case CollectionElementCategory::Cell:
            if (auto cell = takePrefetchedCell(attributes->indexPath(), *attributes)) {
                return cell;
            }
            return createPreparedCell(attributes->indexPath(), attributes, true);
        case CollectionElementCategory::SupplementaryView:
            return createPreparedSupplementaryView(attributes);
        case CollectionElementCategory::DecorationView:
            return createDecorationView(attributes);
    }
    return nullptr;
}

// MARK: - Visible views

ipr::Rect CollectionView::visibleBounds() const {
    // No overscan; inside an animation the rect of the previous pass is kept so views that animate out
    // stay alive.
    auto rect = bounds();
    if (detail::ViewAnimationState::isCapturing() && intersects(rect, lastVisibleBounds_)) {
        rect = unionRect(rect, lastVisibleBounds_);
    }
    return rect;
}

std::shared_ptr<CollectionReusableView>
CollectionView::visibleViewForLayoutAttributes(const CollectionViewLayoutAttributes &attributes) const {
    return subviewManager_->visibleViews().view(
        attributes.representedElementCategory(), attributes.representedElementKind(), attributes.indexPath()
    );
}

void CollectionView::setNeedsVisibleCellsUpdate(bool needsUpdate, bool withLayoutAttributes) {
    if (needsUpdate) {
        scheduledUpdateVisibleCells_ = true;
    }
    if (withLayoutAttributes) {
        scheduledUpdateVisibleCellLayoutAttributes_ = true;
    }
    if ((scheduledUpdateVisibleCells_ || scheduledUpdateVisibleCellLayoutAttributes_) && !performingLayout_) {
        setNeedsLayout();
    }
}

void CollectionView::suspendReloads() {
    ++reloadingSuspendedCount_;
}

void CollectionView::resumeReloads() {
    if (reloadingSuspendedCount_ > 0) {
        --reloadingSuspendedCount_;
    }
    if (reloadingSuspendedCount_ != 0) {
        return;
    }
    if (reloadSkippedDuringSuspension_) {
        reloadSkippedDuringSuspension_ = false;
        reloadData();
    } else if (scheduledUpdateVisibleCells_ && !performingLayout_) {
        setNeedsLayout();
    }
}

void CollectionView::invalidateWithBlock(std::function<void()> block) {
    // Deferred to the end of a visible-cells pass so the cache is never dropped in the middle of one.
    if (updatingVisibleCells_) {
        invalidationBlocks_.push_back(std::move(block));
        return;
    }
    block();
}

void CollectionView::setContentSizeFromLayout(ipr::Size size) {
    if (size == contentSize()) {
        return;
    }
    setContentSize({std::max(0.0, size.width), std::max(0.0, size.height)});
    adjustContentOffsetIfNecessary();
}

void CollectionView::layoutSubviews() {
    ScrollView::layoutSubviews();
    updateBackgroundView();
    if (updatingLayout_ || performingLayout_ || !dataSource()) {
        return;
    }
    attachLayoutIfNeeded();
    if (const auto layout = collectionViewLayout()) {
        const auto color = layout->defaultBackgroundColor();
        const bool own = backgroundColor() != Color::clear() && backgroundColor() != appliedLayoutBackground_;
        if (color && !own && backgroundColor() != *color) {
            setBackgroundColor(*color);
            appliedLayoutBackground_ = color;
        }
    }
    const auto lifetime = shared_from_this();
    performingLayout_ = true;
    try {
        // UIKit updates cell configurations in the update-properties pass that precedes layout, so a fill
        // that changes for a highlight or selection reaches the layout in the same pass.
        subviewManager_->visibleViews().enumerate(
            [](CollectionElementCategory category, const std::string &, const IndexPath &, const auto &view) {
                if (category == CollectionElementCategory::Cell) {
                    std::static_pointer_cast<CollectionViewCell>(view)->updateConfigurationIfNeeded();
                }
            }
        );
        reloadDataIfNeeded();
        collectionViewData_->validateLayoutInRect(visibleBounds());
        if (scheduledUpdateVisibleCells_ && reloadingSuspendedCount_ == 0) {
            const size_t created = updateVisibleCellsNow(true);
            updatePrefetchedCells(created == 0);
        }
    } catch (...) {
        performingLayout_ = false;
        throw;
    }
    performingLayout_ = false;
    updateSwipeActionController();
    if ((scheduledUpdateVisibleCells_ || scheduledUpdateVisibleCellLayoutAttributes_) &&
        reloadingSuspendedCount_ == 0) {
        setNeedsLayout();
    }
    doneFirstLayout_ = true;
}

size_t CollectionView::updateVisibleCellsNow(bool createViews) {
    if (reloadingSuspendedCount_ > 0 || updateAnimationCount_ > 0) {
        return 0;
    }
    const auto lifetime = shared_from_this();
    suspendReloads();
    const bool wasUpdatingVisibleCells = std::exchange(updatingVisibleCells_, true);
    const auto attributes = collectionViewData_->layoutAttributesForElementsInRect(visibleBounds());
    if (createViews) {
        scheduledUpdateVisibleCells_ = false;
    }
    updateOrthogonalScrollViews();
    setContentSizeFromLayout(collectionViewData_->collectionViewContentRect().size);
    SubviewCollection leftovers = subviewManager_->visibleViews();
    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> toCreate;
    for (const auto &element : attributes) {
        const auto view = visibleViewForLayoutAttributes(*element);
        if (view) {
            leftovers.removeView(
                element->representedElementCategory(), element->representedElementKind(), element->indexPath()
            );
            if (element->representedElementCategory() == CollectionElementCategory::Cell) {
                notifyWillDisplay(view, CollectionElementCategory::Cell);
            }
        } else if (!element->isHidden()) {
            toCreate.push_back(element);
        }
    }
    removeVisibleViews(leftovers);
    const bool refreshAttributes = scheduledUpdateVisibleCellLayoutAttributes_;
    if (!reloadSkippedDuringSuspension_) {
        scheduledUpdateVisibleCellLayoutAttributes_ = false;
    }
    size_t created = createViews ? createVisibleViews(toCreate) : 0;
    if (!reloadSkippedDuringSuspension_) {
        lastVisibleBounds_ = visibleBounds();
        if (refreshAttributes) {
            updateLayoutAttributesForExistingVisibleViews();
        }
        processViewSpecificInvalidationsForVisibleViews();
    }
    lastLayoutOffset_ = contentOffset();
    updatingVisibleCells_ = wasUpdatingVisibleCells;
    resumeReloads();
    const auto blocks = std::move(invalidationBlocks_);
    invalidationBlocks_.clear();
    for (const auto &block : blocks) {
        block();
    }
    if (createViews && scheduledUpdateVisibleCells_ && reloadingSuspendedCount_ == 0) {
        // Something invalidated the layout during the pass: drop the cached layout and run again.
        collectionViewData_->invalidate(true);
        if (++updateVisibleCellsRecursionCount_ >= 100) {
            updateVisibleCellsRecursionCount_ = 0;
            throw std::logic_error(
                "CollectionView is stuck in an update/layout feedback loop: the layout is invalidated "
                "during every visible cells update"
            );
        }
        created += updateVisibleCellsNow(true);
        --updateVisibleCellsRecursionCount_;
    }
    if (updateVisibleCellsRecursionCount_ == 0) {
        subviewManager_->viewsPreparingForDisplay().clear();
    }
    auto &dequeued = subviewManager_->dequeuedViews();
    if (!dequeued.empty()) {
        // Any dequeued view that was never returned is hidden again before reporting the error.
        const auto views = std::move(dequeued);
        dequeued.clear();
        for (const auto &view : views) {
            view->hiddenForReuse_ = true;
            View::performWithoutAnimation([&] { view->setHidden(true); });
        }
        throw std::logic_error(
            "Expected dequeued view to be returned to the collection view in preparation for display. When "
            "the "
            "collection view's data source is asked to provide a view for a given index path, ensure that a "
            "single view "
            "is dequeued and returned to the collection view."
        );
    }
    return created;
}

void CollectionView::removeVisibleViews(const SubviewCollection &views) {
    // Every view that left the visible rect is enqueued before new views are created.
    views.enumerate([&](CollectionElementCategory category,
                        const std::string &kind,
                        const IndexPath &indexPath,
                        const auto &view) {
        switch (category) {
            case CollectionElementCategory::Cell:
                invalidatedItemIndexPaths_.erase(indexPath);
                break;
            case CollectionElementCategory::SupplementaryView:
                invalidatedSupplementaryIndexPaths_[kind].erase(indexPath);
                break;
            case CollectionElementCategory::DecorationView:
                invalidatedDecorationIndexPaths_[kind].erase(indexPath);
                break;
        }
        if (view->updateAnimationCount_ > 0) {
            return;
        }
        subviewManager_->visibleViews().removeView(category, kind, indexPath);
        if (category == CollectionElementCategory::Cell) {
            cacheOrReuseCell(std::static_pointer_cast<CollectionViewCell>(view), indexPath);
        } else {
            reuseSupplementaryView(view);
        }
    });
}

size_t CollectionView::createVisibleViews(
    const std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> &attributes
) {
    // Cells, then supplementary views, then decoration views.
    size_t created = 0;
    for (const auto category :
         {CollectionElementCategory::Cell,
          CollectionElementCategory::SupplementaryView,
          CollectionElementCategory::DecorationView}) {
        for (const auto &element : attributes) {
            if (element->representedElementCategory() != category || reloadSkippedDuringSuspension_) {
                continue;
            }
            if (interactiveMovement_ && category == CollectionElementCategory::Cell &&
                element->indexPath() == interactiveMovement_->currentIndexPath &&
                interactiveMovement_->cell) {
                continue;
            }
            const auto view = createView(element);
            if (!view) {
                continue;
            }
            ++created;
            subviewManager_->visibleViews().setView(
                view, category, element->representedElementKind(), element->indexPath()
            );
            subviewManager_->viewsPreparingForDisplay().insert(view.get());
            if (category == CollectionElementCategory::Cell &&
                (selectedIndexPaths_.count(element->indexPath()) ||
                 highlightedIndexPaths_.count(element->indexPath())) &&
                !std::static_pointer_cast<CollectionViewCell>(view)->backgroundFillIsCustomized()) {
                itemBackgroundChanged(element->indexPath());
            }
        }
    }
    return created;
}

void CollectionView::updateLayoutAttributesForExistingVisibleViews() {
    const auto visible = subviewManager_->visibleViews();
    visible.enumerate([&](CollectionElementCategory category,
                          const std::string &kind,
                          const IndexPath &indexPath,
                          const auto &view) {
        if (interactiveMovement_ && view == interactiveMovement_->cell) {
            return;
        }
        std::shared_ptr<CollectionViewLayoutAttributes> attributes;
        switch (category) {
            case CollectionElementCategory::Cell:
                attributes = collectionViewData_->layoutAttributesForItemAtIndexPath(indexPath);
                break;
            case CollectionElementCategory::SupplementaryView:
                if (indexPath.item == IndexPath::NotFound ||
                    indexPath.section < collectionViewData_->numberOfSections()) {
                    attributes =
                        collectionViewData_->layoutAttributesForSupplementaryElementOfKind(kind, indexPath);
                }
                break;
            case CollectionElementCategory::DecorationView:
                attributes = collectionViewData_->layoutAttributesForDecorationViewOfKind(kind, indexPath);
                break;
        }
        if (!attributes) {
            if (view->updateAnimationCount_ > 0) {
                return;
            }
            // UIKit raises "missing final attributes"; a view whose element vanished is recycled.
            subviewManager_->visibleViews().removeView(category, kind, indexPath);
            reuseView(view, true);
            return;
        }
        if (view->superview() != controlledSubviewParent(*attributes)) {
            addControlledSubview(view, *attributes, true);
        } else if (!view->layoutAttributes() || attributes->zIndex() != view->layoutAttributes()->zIndex()) {
            addControlledSubview(view, *attributes, false);
        }
        if (attributes->isHidden()) {
            subviewManager_->visibleViews().removeView(category, kind, indexPath);
            if (category == CollectionElementCategory::Cell) {
                cacheOrReuseCell(std::static_pointer_cast<CollectionViewCell>(view), indexPath);
            } else {
                reuseSupplementaryView(view);
            }
            return;
        }
        const bool isNew = subviewManager_->viewsPreparingForDisplay().count(view.get()) != 0;
        const auto apply = [&] { applyLayoutAttributes(attributes, view, false); };
        if (isNew) {
            View::performWithoutAnimation(apply);
        } else {
            apply();
        }
        checkForPreferredAttributes(view, attributes);
    });
}

void CollectionView::processViewSpecificInvalidationsForVisibleViews() {
    const auto items = std::move(invalidatedItemIndexPaths_);
    invalidatedItemIndexPaths_.clear();
    for (const auto &indexPath : items) {
        const auto view =
            subviewManager_->visibleViews().view(CollectionElementCategory::Cell, {}, indexPath);
        if (!view || (interactiveMovement_ && view == interactiveMovement_->cell)) {
            continue;
        }
        const auto attributes = collectionViewData_->layoutAttributesForItemAtIndexPath(indexPath);
        if (!attributes) {
            throw std::logic_error(
                "No attributes returned for invalidated item at index path " + describe(indexPath)
            );
        }
        view->preferredAttributesValid_ = false;
        checkForPreferredAttributes(view, attributes);
        applyLayoutAttributes(attributes, view);
    }
    const auto process = [&](std::map<std::string, std::set<IndexPath>> &lists,
                             CollectionElementCategory category) {
        const auto pending = std::move(lists);
        lists.clear();
        for (const auto &[kind, indexPaths] : pending) {
            for (const auto &indexPath : indexPaths) {
                const auto view = subviewManager_->visibleViews().view(category, kind, indexPath);
                if (!view) {
                    continue;
                }
                const auto attributes =
                    category == CollectionElementCategory::SupplementaryView
                        ? collectionViewData_->layoutAttributesForSupplementaryElementOfKind(kind, indexPath)
                        : collectionViewData_->layoutAttributesForDecorationViewOfKind(kind, indexPath);
                if (!attributes) {
                    continue;
                }
                view->preferredAttributesValid_ = false;
                checkForPreferredAttributes(view, attributes);
                applyLayoutAttributes(attributes, view);
            }
        }
    };
    process(invalidatedSupplementaryIndexPaths_, CollectionElementCategory::SupplementaryView);
    process(invalidatedDecorationIndexPaths_, CollectionElementCategory::DecorationView);
}

void CollectionView::checkForPreferredAttributes(
    const std::shared_ptr<CollectionReusableView> &view,
    const std::shared_ptr<CollectionViewLayoutAttributes> &attributes
) {
    // A self-sizing layout asks the view once per attribute change for the attributes it prefers.
    if (!layout_->estimatesSizes() || view->preferredAttributesValid_ || !attributes) {
        return;
    }
    view->preferredAttributesValid_ = true;
    view->constrainsWidth_ = layout_->constrainsWidthForSelfSizing(*attributes);
    view->constrainsHeight_ = layout_->constrainsHeightForSelfSizing(*attributes);
    View::performWithoutAnimation([&] { view->setLayoutAttributes(attributes, false); });
    auto preferred = view->preferredLayoutAttributesFittingAttributes(attributes);
    if (!preferred) {
        throw std::logic_error(
            "Received null preferred attributes from preferredLayoutAttributesFittingAttributes"
        );
    }
    const double scale = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
    const auto frame = preferred->frame();
    const ipr::Rect rounded{
        roundToScale(frame.origin.x, scale),
        roundToScale(frame.origin.y, scale),
        roundToScale(frame.size.width, scale),
        roundToScale(frame.size.height, scale),
    };
    if (rounded != frame) {
        if (preferred == attributes) {
            preferred = attributes->copy();
        }
        preferred->setFrame(rounded);
    }
    if (preferred == attributes ||
        !layout_->shouldInvalidateLayoutForPreferredLayoutAttributes(preferred, attributes)) {
        return;
    }
    auto context = layout_->invalidationContextForPreferredLayoutAttributes(preferred, attributes);
    if (context) {
        context->intent_ = CollectionViewLayoutInvalidationIntent::PreferredAttributes;
        layout_->invalidateLayoutWithContext(context);
    }
}

// MARK: - Bounds and invalidation

void CollectionView::setBounds(ipr::Rect bounds) {
    if (bounds == this->bounds()) {
        return;
    }
    setBoundsForLayout(bounds, [&] { ScrollView::setBounds(bounds); });
}

void CollectionView::setFrame(ipr::Rect frame) {
    auto newBounds = bounds();
    newBounds.size = frame.size;
    if (newBounds == bounds()) {
        ScrollView::setFrame(frame);
        return;
    }
    setBoundsForLayout(newBounds, [&] { ScrollView::setFrame(frame); });
}

void CollectionView::setBoundsForLayout(ipr::Rect newBounds, const std::function<void()> &apply) {
    if (updatingLayout_ || weak_from_this().expired()) {
        apply();
        return;
    }
    const auto oldBounds = bounds();
    const bool prepared = collectionViewData_->isLayoutPrepared();
    std::shared_ptr<CollectionViewLayoutInvalidationContext> context;
    if (prepared && layout_->shouldInvalidateLayoutForBoundsChange(newBounds)) {
        context = layout_->invalidationContextForBoundsChange(newBounds);
        if (context && context->intent_ == CollectionViewLayoutInvalidationIntent::Unspecified) {
            context->intent_ = oldBounds.size == newBounds.size
                                   ? CollectionViewLayoutInvalidationIntent::OriginChange
                                   : CollectionViewLayoutInvalidationIntent::SizeChange;
        }
    }
    apply();
    if (context) {
        layout_->invalidateLayoutUsingContext(context);
        setNeedsVisibleCellsUpdate(true, context->invalidatedSupplementaries_.empty());
    } else {
        setNeedsVisibleCellsUpdate(true, !prepared);
    }
}

void CollectionView::invalidateLayoutWithContext(
    const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context
) {
    using Intent = CollectionViewLayoutInvalidationIntent;
    const auto intent = context->intent_;
    if (intent != Intent::OriginChange && intent != Intent::PreferredAttributes &&
        intent != Intent::OrthogonalScrolling && intent != Intent::Update && intent != Intent::SwipeActions &&
        intent != Intent::PreferredSizingData && intent != Intent::RefreshVisibleElementAttributes &&
        intent != Intent::DeferredWork) {
        resetPrefetchState();
    }
    const bool full = context->requiresFullCacheInvalidation();
    if (full && intent != Intent::OriginChange && intent != Intent::PreferredAttributes &&
        intent != Intent::OrthogonalScrolling && intent != Intent::DeferredWork) {
        subviewManager_->visibleViews().enumerate(
            [](CollectionElementCategory, const std::string &, const IndexPath &, const auto &view) {
                view->preferredAttributesValid_ = false;
            }
        );
    }
    if (full) {
        const bool keepCounts = !context->invalidateEverything_;
        invalidateWithBlock([this, keepCounts] { collectionViewData_->invalidate(keepCounts); });
    } else {
        const auto items = context->invalidatedItems_;
        const auto supplementaries = context->invalidatedSupplementaries_;
        const auto decorations = context->invalidatedDecorations_;
        invalidateWithBlock([this, items, supplementaries, decorations] {
            collectionViewData_->invalidateItemsAtIndexPaths(items);
            collectionViewData_->invalidateSupplementaryIndexPaths(supplementaries);
            collectionViewData_->invalidateDecorationIndexPaths(decorations);
        });
        invalidatedItemIndexPaths_.insert(items.begin(), items.end());
        for (const auto &[kind, indexPaths] : supplementaries) {
            invalidatedSupplementaryIndexPaths_[kind].insert(indexPaths.begin(), indexPaths.end());
        }
        for (const auto &[kind, indexPaths] : decorations) {
            invalidatedDecorationIndexPaths_[kind].insert(indexPaths.begin(), indexPaths.end());
        }
    }
    if (intent != Intent::DeferredWork) {
        setNeedsVisibleCellsUpdate(true, !full);
    }
    if (context->contentOffsetAdjustment_ != ipr::Point{}) {
        const auto offset = contentOffset();
        applyContentOffset(
            {offset.x + context->contentOffsetAdjustment_.x, offset.y + context->contentOffsetAdjustment_.y}
        );
    }
    if (context->contentSizeAdjustment_ != ipr::Size{}) {
        const auto size = collectionViewData_->contentSize();
        const ipr::Size adjusted{
            size.width + context->contentSizeAdjustment_.width,
            size.height + context->contentSizeAdjustment_.height
        };
        setContentSize({std::max(0.0, adjusted.width), std::max(0.0, adjusted.height)});
        collectionViewData_->setContentSize(adjusted);
    }
    if (dataSource() && intent != Intent::OrthogonalScrolling && intent != Intent::DeferredWork) {
        setNeedsVisibleCellsUpdate(true, true);
    }
}

// MARK: - Reloading

void CollectionView::reloadDataIfNeeded() {
    if (needsReload_ && !reloading_ && reloadingSuspendedCount_ == 0) {
        reloadData();
    }
}

void CollectionView::reloadData() {
    if (reloadingSuspendedCount_ > 0) {
        reloadSkippedDuringSuspension_ = true;
        return;
    }
    const auto lifetime = weak_from_this().expired() ? nullptr : shared_from_this();
    attachLayoutIfNeeded();
    suspendReloads();
    reloading_ = true;
    if (interactiveMovement_) {
        cancelInteractiveMovement();
    }
    const auto visible = subviewManager_->visibleViews();
    visible.enumerate([&](CollectionElementCategory category,
                          const std::string &kind,
                          const IndexPath &indexPath,
                          const auto &view) {
        if (view->updateAnimationCount_ > 0) {
            return;
        }
        subviewManager_->visibleViews().removeView(category, kind, indexPath);
        if (category == CollectionElementCategory::Cell) {
            reuseCell(std::static_pointer_cast<CollectionViewCell>(view), true);
        } else {
            reuseSupplementaryView(view);
        }
    });
    selectedIndexPaths_.clear();
    highlightedIndexPaths_.clear();
    pendingSelectionIndexPath_.reset();
    setNeedsVisibleCellsUpdate(true, true);
    invalidateWithBlock([this] { collectionViewData_->invalidate(false); });
    auto context = layout_->makeInvalidationContext();
    context->invalidateDataSourceCounts_ = true;
    context->invalidateEverything_ = true;
    context->intent_ = CollectionViewLayoutInvalidationIntent::ReloadData;
    layout_->invalidateLayoutUsingContext(context);
    resetUpdateItemArrays();
    invalidatedItemIndexPaths_.clear();
    invalidatedSupplementaryIndexPaths_.clear();
    invalidatedDecorationIndexPaths_.clear();
    needsReload_ = false;
    reloading_ = false;
    updateAnimationCount_ = 0;
    resetPrefetchState();
    updateFlipsHorizontalAxisForView(*this);
    resumeReloads();
}

size_t CollectionView::numberOfSections() {
    reloadDataIfNeeded();
    return collectionViewData_->numberOfSections();
}

size_t CollectionView::numberOfItemsInSection(size_t section) {
    reloadDataIfNeeded();
    return collectionViewData_->numberOfItemsInSection(section);
}

// MARK: - Queries

std::shared_ptr<CollectionViewCell> CollectionView::cellForItemAtIndexPath(const IndexPath &indexPath) {
    reloadDataIfNeeded();
    auto &model = currentUpdate_ ? currentUpdate_->oldModel() : *collectionViewData_;
    if (!model.globalIndexForItemAtIndexPath(indexPath)) {
        return nullptr;
    }
    const auto view = subviewManager_->visibleViews().view(CollectionElementCategory::Cell, {}, indexPath);
    if (view) {
        return std::static_pointer_cast<CollectionViewCell>(view);
    }
    const auto cached = prefetch_->cacheItems.find(indexPath);
    return cached == prefetch_->cacheItems.end() ? nullptr : cached->second.cell;
}

std::vector<std::shared_ptr<CollectionViewCell>> CollectionView::visibleCells() const {
    std::vector<std::shared_ptr<CollectionViewCell>> cells;
    for (const auto &[indexPath, view] : subviewManager_->visibleViews().cells()) {
        cells.push_back(std::static_pointer_cast<CollectionViewCell>(view));
    }
    return cells;
}

std::vector<IndexPath> CollectionView::indexPathsForVisibleItems() const {
    std::vector<IndexPath> indexPaths;
    for (const auto &[indexPath, view] : subviewManager_->visibleViews().cells()) {
        indexPaths.push_back(indexPath);
    }
    return indexPaths;
}

std::optional<IndexPath>
CollectionView::indexPathForCell(const std::shared_ptr<CollectionViewCell> &cell) const {
    for (const auto &[indexPath, view] : subviewManager_->visibleViews().cells()) {
        if (view == cell) {
            return indexPath;
        }
    }
    for (const auto &[indexPath, item] : prefetch_->cacheItems) {
        if (item.cell == cell) {
            return indexPath;
        }
    }
    return std::nullopt;
}

std::optional<IndexPath> CollectionView::indexPathForItemAtPoint(ipr::Point point) {
    // The item with the greatest zIndex at the point, the first in global order on ties.
    reloadDataIfNeeded();
    attachLayoutIfNeeded();
    const auto attributes =
        collectionViewData_->layoutAttributesForElementsInRect({point.x, point.y, 1, 1}, true);
    std::shared_ptr<CollectionViewLayoutAttributes> best;
    for (const auto &element : attributes) {
        if (!best || element->zIndex() > best->zIndex()) {
            best = element;
        }
    }
    if (!best) {
        return std::nullopt;
    }
    return best->indexPath();
}

std::shared_ptr<CollectionReusableView> CollectionView::supplementaryViewForElementKind(
    const std::string &elementKind, const IndexPath &indexPath
) const {
    return subviewManager_->visibleViews().view(
        CollectionElementCategory::SupplementaryView, elementKind, indexPath
    );
}

std::vector<std::shared_ptr<CollectionReusableView>>
CollectionView::visibleSupplementaryViewsOfKind(const std::string &elementKind) const {
    std::vector<std::shared_ptr<CollectionReusableView>> views;
    for (const auto &[indexPath, view] : subviewManager_->visibleViews().supplementariesOfKind(elementKind)) {
        views.push_back(view);
    }
    return views;
}

std::vector<IndexPath>
CollectionView::indexPathsForVisibleSupplementaryElementsOfKind(const std::string &elementKind) const {
    std::vector<IndexPath> indexPaths;
    for (const auto &[indexPath, view] : subviewManager_->visibleViews().supplementariesOfKind(elementKind)) {
        indexPaths.push_back(indexPath);
    }
    return indexPaths;
}

std::optional<IndexPath>
CollectionView::indexPathForSupplementaryView(const std::shared_ptr<CollectionReusableView> &view) const {
    if (!view) {
        return std::nullopt;
    }
    for (const auto &[indexPath, candidate] :
         subviewManager_->visibleViews().supplementariesOfKind(view->elementKind_)) {
        if (candidate == view) {
            return indexPath;
        }
    }
    return std::nullopt;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionView::layoutAttributesForItemAtIndexPath(const IndexPath &indexPath) {
    reloadDataIfNeeded();
    attachLayoutIfNeeded();
    const auto attributes = collectionViewData_->layoutAttributesForItemAtIndexPath(indexPath);
    return attributes ? attributes->copy() : nullptr;
}

std::shared_ptr<CollectionViewLayoutAttributes> CollectionView::layoutAttributesForSupplementaryElementOfKind(
    const std::string &elementKind, const IndexPath &indexPath
) {
    reloadDataIfNeeded();
    attachLayoutIfNeeded();
    const auto attributes =
        collectionViewData_->layoutAttributesForSupplementaryElementOfKind(elementKind, indexPath);
    return attributes ? attributes->copy() : nullptr;
}

// MARK: - Background view

void CollectionView::setBackgroundView(std::shared_ptr<View> view) {
    if (view == backgroundView_) {
        return;
    }
    if (backgroundView_) {
        backgroundView_->removeFromSuperview();
    }
    backgroundView_ = std::move(view);
    if (backgroundView_) {
        insertSubview(backgroundView_, 0);
        updateFlipsHorizontalAxisForView(*backgroundView_);
        updateBackgroundView();
    }
}

void CollectionView::updateBackgroundView() {
    // The background covers the viewport and stays behind every cell.
    if (!backgroundView_) {
        return;
    }
    View::performWithoutAnimation([&] { backgroundView_->setFrame(bounds()); });
    updateFlipsHorizontalAxisForView(*backgroundView_);
    const auto children = subviews();
    if (!children.empty() && children.front() != backgroundView_) {
        insertSubview(backgroundView_, 0);
    }
}

void CollectionView::updateSwipeActionController() {
    const auto layout = std::dynamic_pointer_cast<CollectionViewCompositionalLayout>(layout_);
    const bool enabled = layout && layout->hasSwipeActions();
    if (enabled && !swipeActions_) {
        const auto weak = std::weak_ptr(shared_from_this());
        swipeActions_ = std::make_shared<detail::list::SwipeActionController>(
            [weak](IndexPath path, bool leading) -> std::optional<SwipeActionsConfiguration> {
                const auto owner = weak.lock();
                const auto layout =
                    owner ? std::dynamic_pointer_cast<CollectionViewCompositionalLayout>(owner->layout_)
                          : nullptr;
                const auto config = layout ? layout->listConfigurationForSection(path.section) : nullptr;
                if (!config) {
                    return std::nullopt;
                }
                const auto provider = leading ? config->leadingSwipeActionsConfigurationProvider
                                              : config->trailingSwipeActionsConfigurationProvider;
                return provider ? provider(path) : std::nullopt;
            }
        );
        addInteraction(swipeActions_);
    } else if (!enabled && swipeActions_) {
        removeInteraction(swipeActions_);
        swipeActions_.reset();
    }
    if (swipeActions_) {
        swipeActions_->updateLayout();
    }
}

void CollectionView::didMoveToWindow() {
    ScrollView::didMoveToWindow();
    if (!window()) {
        if (swipeActions_) {
            swipeActions_->reset();
        }
        cancelTouches();
    }
}

bool CollectionView::contentScrollsAlongXAxis() const {
    const auto layout = collectionViewLayout();
    return ScrollView::contentScrollsAlongXAxis() ||
           (layout && layout->layoutAxis() == CollectionViewLayoutAxis::Horizontal);
}

bool CollectionView::contentScrollsAlongYAxis() const {
    const auto layout = collectionViewLayout();
    return ScrollView::contentScrollsAlongYAxis() ||
           (layout && layout->layoutAxis() == CollectionViewLayoutAxis::Vertical);
}

void CollectionView::safeAreaInsetsDidChange() {
    ScrollView::safeAreaInsetsDidChange();
    invalidateLayoutForEnvironmentChange(CollectionViewLayoutInvalidationIntent::ScrollViewAdjustments);
}

void CollectionView::setAlwaysBounceHorizontal(bool enabled) {
    alwaysBounceSetExplicitly_ = true;
    ScrollView::setAlwaysBounceHorizontal(enabled);
}

void CollectionView::setAlwaysBounceVertical(bool enabled) {
    alwaysBounceSetExplicitly_ = true;
    ScrollView::setAlwaysBounceVertical(enabled);
}

void CollectionView::setDefaultAlwaysBounce(bool vertical, bool horizontal) {
    if (alwaysBounceSetExplicitly_) {
        return;
    }
    ScrollView::setAlwaysBounceVertical(vertical);
    ScrollView::setAlwaysBounceHorizontal(horizontal);
}

void CollectionView::layoutAdjustmentsDidChange() {
    ScrollView::layoutAdjustmentsDidChange();
    if (layout_) {
        layout_->scrollViewLayoutAdjustmentsChanged();
    }
}

void CollectionView::traitCollectionDidChange(const TraitCollection &previous) {
    ScrollView::traitCollectionDidChange(previous);
    // UIKit registers _layoutDirectionTraitDidChange for the layout direction trait.
    if (previous.layoutDirection != traitCollection().layoutDirection) {
        layoutDirectionTraitDidChange();
    }
    if (previous != traitCollection()) {
        invalidateLayoutForEnvironmentChange(
            CollectionViewLayoutInvalidationIntent::TraitsOrObservationChanges
        );
    }
}

void CollectionView::invalidateLayoutForEnvironmentChange(CollectionViewLayoutInvalidationIntent intent) {
    if (!layout_ || !collectionViewData_->isLayoutPrepared() || weak_from_this().expired()) {
        return;
    }
    auto context = layout_->makeInvalidationContext();
    context->intent_ = intent;
    layout_->invalidateLayoutUsingContext(context);
    setNeedsVisibleCellsUpdate(true, true);
}

} // namespace uiui
