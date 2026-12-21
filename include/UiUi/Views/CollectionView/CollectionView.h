//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionViewCell.h"
#include "UiUi/Views/CollectionView/CollectionViewLayout.h"
#include "UiUi/Views/CollectionView/IndexPath.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include "UiUi/Views/CollectionView/CollectionViewUpdateItem.h"
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace uiui {

namespace detail::list {
class SwipeActionController;
}

class ContextMenuConfiguration;
class CollectionView;

namespace detail::collectionView {
class CollectionViewContextMenuInteraction;
class CollectionViewData;
class CollectionViewUpdate;
class SubviewCollection;
class SubviewManager;
} // namespace detail::collectionView

namespace detail {
class OrthogonalScrollerSectionController;
}

namespace detail::diffable {
class CollectionViewDiffableDataSourceBase;
}

// UICollectionViewScrollPosition. At most one vertical and one horizontal position may be combined.
enum class CollectionViewScrollPosition : unsigned {
    None = 0,
    Top = 1 << 0,
    CenteredVertically = 1 << 1,
    Bottom = 1 << 2,
    Left = 1 << 3,
    CenteredHorizontally = 1 << 4,
    Right = 1 << 5,
};

constexpr CollectionViewScrollPosition
operator|(CollectionViewScrollPosition a, CollectionViewScrollPosition b) {
    return static_cast<CollectionViewScrollPosition>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}

constexpr bool contains(CollectionViewScrollPosition set, CollectionViewScrollPosition position) {
    return (static_cast<unsigned>(set) & static_cast<unsigned>(position)) != 0;
}

// UICollectionViewDataSource. The collection view holds its data source weakly.
class CollectionViewDataSource {
    public:
    virtual ~CollectionViewDataSource() = default;

    virtual size_t numberOfSections(CollectionView &) {
        return 1;
    }

    virtual size_t numberOfItemsInSection(CollectionView &collectionView, size_t section) = 0;

    // Must return a cell obtained from dequeueReusableCell.
    virtual std::shared_ptr<CollectionViewCell>
    cellForItemAtIndexPath(CollectionView &collectionView, const IndexPath &indexPath) = 0;

    // Must return a view obtained from dequeueReusableSupplementaryView for every supplementary
    // element the layout returns.
    virtual std::shared_ptr<CollectionReusableView> viewForSupplementaryElementOfKind(
        CollectionView &collectionView, const std::string &kind, const IndexPath &indexPath
    );

    virtual bool canMoveItemAtIndexPath(CollectionView &, const IndexPath &) {
        return false;
    }

    virtual void moveItemAtIndexPath(CollectionView &, const IndexPath &, const IndexPath &) {}
};

// UICollectionViewDataSourcePrefetching.
class CollectionViewDataSourcePrefetching {
    public:
    virtual ~CollectionViewDataSourcePrefetching() = default;

    virtual void
    prefetchItemsAtIndexPaths(CollectionView &collectionView, const std::vector<IndexPath> &indexPaths) = 0;

    virtual void cancelPrefetchingForItemsAtIndexPaths(CollectionView &, const std::vector<IndexPath> &) {}
};

// UICollectionViewDelegate. Methods returning std::optional report "not implemented" with
// std::nullopt, which selects UIKit's behavior for a delegate that does not respond to them.
class CollectionViewDelegate : public ScrollViewDelegate {
    public:
    virtual bool shouldHighlightItemAtIndexPath(CollectionView &, const IndexPath &) {
        return true;
    }

    virtual void didHighlightItemAtIndexPath(CollectionView &, const IndexPath &) {}

    virtual void didUnhighlightItemAtIndexPath(CollectionView &, const IndexPath &) {}

    virtual bool shouldSelectItemAtIndexPath(CollectionView &, const IndexPath &) {
        return true;
    }

    virtual bool shouldDeselectItemAtIndexPath(CollectionView &, const IndexPath &) {
        return true;
    }

    virtual void didSelectItemAtIndexPath(CollectionView &, const IndexPath &) {}

    virtual void didDeselectItemAtIndexPath(CollectionView &, const IndexPath &) {}

    // Primary actions run only when performPrimaryActionForItemAtIndexPath is implemented, which
    // implementers report by returning true from implementsPrimaryAction.
    virtual bool implementsPrimaryAction() const {
        return false;
    }

    virtual std::optional<bool>
    canPerformPrimaryActionForItemAtIndexPath(CollectionView &, const IndexPath &) {
        return std::nullopt;
    }

    virtual void performPrimaryActionForItemAtIndexPath(CollectionView &, const IndexPath &) {}

    // Override with the configuration provider to enable item and background menus.
    virtual bool implementsContextMenuConfiguration() const {
        return false;
    }

    virtual std::shared_ptr<ContextMenuConfiguration> contextMenuConfigurationForItemsAtIndexPaths(
        CollectionView &, const std::vector<IndexPath> &, ipr::Point
    ) {
        return nullptr;
    }

    virtual void willDisplayContextMenu(CollectionView &, const ContextMenuConfiguration &) {}

    virtual void willEndContextMenuInteraction(CollectionView &, const ContextMenuConfiguration &) {}

    virtual void
    willPerformPreviewActionForMenuWithConfiguration(CollectionView &, const ContextMenuConfiguration &) {}

    virtual void willDisplayCell(CollectionView &, CollectionViewCell &, const IndexPath &) {}

    virtual void willDisplaySupplementaryView(
        CollectionView &, CollectionReusableView &, const std::string &, const IndexPath &
    ) {}

    virtual void didEndDisplayingCell(CollectionView &, CollectionViewCell &, const IndexPath &) {}

    virtual void didEndDisplayingSupplementaryView(
        CollectionView &, CollectionReusableView &, const std::string &, const IndexPath &
    ) {}

    // The content offset to use after an update or a layout change.
    virtual std::optional<ipr::Point>
    targetContentOffsetForProposedContentOffset(CollectionView &, ipr::Point) {
        return std::nullopt;
    }

    // Retargets an item during interactive movement.
    virtual std::optional<IndexPath>
    targetIndexPathForMoveFromItemAtIndexPath(CollectionView &, const IndexPath &, const IndexPath &) {
        return std::nullopt;
    }
};

// UICollectionView: a scroll view that displays the elements a CollectionViewLayout positions, with
// cells and supplementary views supplied by a data source and reused as they scroll out of view.
//
// Construct with shared ownership and a layout, and use it on the owning UI thread. The data
// source, delegate and prefetch data source are held weakly.
class CollectionView : public ScrollView {
    public:
    using CellFactory = std::function<std::shared_ptr<CollectionViewCell>()>;
    using ReusableViewFactory = std::function<std::shared_ptr<CollectionReusableView>()>;
    using UpdateCompletion = std::function<void(bool finished)>;

    explicit CollectionView(std::shared_ptr<CollectionViewLayout> layout);

    ~CollectionView() override;

    std::shared_ptr<CollectionView> shared_from_this() {
        return std::static_pointer_cast<CollectionView>(View::shared_from_this());
    }

    // MARK: Data source and delegate

    std::shared_ptr<CollectionViewDataSource> dataSource() const {
        return dataSource_.lock();
    }

    void setDataSource(const std::shared_ptr<CollectionViewDataSource> &dataSource);

    std::shared_ptr<CollectionViewDelegate> delegate() const;

    void setDelegate(const std::shared_ptr<CollectionViewDelegate> &delegate);

    std::shared_ptr<CollectionViewDataSourcePrefetching> prefetchDataSource() const {
        return prefetchDataSource_.lock();
    }

    void
    setPrefetchDataSource(const std::shared_ptr<CollectionViewDataSourcePrefetching> &prefetchDataSource);

    bool isPrefetchingEnabled() const {
        return prefetchingEnabled_;
    }

    void setPrefetchingEnabled(bool enabled);

    // MARK: Layout

    const std::shared_ptr<CollectionViewLayout> &collectionViewLayout() const {
        return layout_;
    }

    void setCollectionViewLayout(
        std::shared_ptr<CollectionViewLayout> layout, bool animated = false, UpdateCompletion completion = {}
    );

    // Drawn below all cells and supplementary views, sized to the collection view's bounds and not
    // scrolled with the content.
    const std::shared_ptr<View> &backgroundView() const {
        return backgroundView_;
    }

    void setBackgroundView(std::shared_ptr<View> view);

    // MARK: Registration and reuse

    void registerCell(const std::string &reuseIdentifier, CellFactory factory);

    template <class Cell> void registerCellClass(const std::string &reuseIdentifier) {
        registerCell(reuseIdentifier, [] { return std::make_shared<Cell>(); });
    }

    void registerSupplementaryView(
        const std::string &elementKind, const std::string &reuseIdentifier, ReusableViewFactory factory
    );

    template <class Supplementary>
    void registerSupplementaryViewClass(const std::string &elementKind, const std::string &reuseIdentifier) {
        registerSupplementaryView(elementKind, reuseIdentifier, [] {
            return std::make_shared<Supplementary>();
        });
    }

    // Throws std::logic_error when no cell is registered for the identifier.
    std::shared_ptr<CollectionViewCell>
    dequeueReusableCell(const std::string &reuseIdentifier, const IndexPath &indexPath);

    template <class Cell>
    std::shared_ptr<Cell>
    dequeueReusableCell(const std::string &reuseIdentifier, const IndexPath &indexPath) {
        return std::dynamic_pointer_cast<Cell>(dequeueReusableCell(reuseIdentifier, indexPath));
    }

    std::shared_ptr<CollectionReusableView> dequeueReusableSupplementaryView(
        const std::string &elementKind, const std::string &reuseIdentifier, const IndexPath &indexPath
    );

    // MARK: Registrations

    // UICollectionView.CellRegistration: a cell type and a configuration handler, registered under a
    // generated reuse identifier the first time a cell is dequeued with it. Create registrations up
    // front and reuse them; one created while the collection view requests a cell throws when used.
    template <class Cell, class Item> class CellRegistration {
        public:
        using Handler = std::function<void(Cell &, const IndexPath &, const Item &)>;
        using Factory = std::function<std::shared_ptr<Cell>()>;

        explicit CellRegistration(Handler handler)
            : CellRegistration([] { return std::make_shared<Cell>(); }, std::move(handler)) {}

        CellRegistration(Factory factory, Handler handler)
            : factory_(std::move(factory)), handler_(std::move(handler)),
              reuseIdentifier_(makeRegistrationIdentifier()), createdDuring_(requestingCollectionView()) {}

        const std::string &reuseIdentifier() const {
            return reuseIdentifier_;
        }

        private:
        friend class CollectionView;

        Factory factory_;
        Handler handler_;
        std::string reuseIdentifier_;
        const CollectionView *createdDuring_ = nullptr;
    };

    // UICollectionView.SupplementaryRegistration.
    template <class Supplementary> class SupplementaryRegistration {
        public:
        using Handler = std::function<void(Supplementary &, const std::string &, const IndexPath &)>;
        using Factory = std::function<std::shared_ptr<Supplementary>()>;

        SupplementaryRegistration(std::string elementKind, Handler handler)
            : SupplementaryRegistration(
                  std::move(elementKind), [] { return std::make_shared<Supplementary>(); }, std::move(handler)
              ) {}

        SupplementaryRegistration(std::string elementKind, Factory factory, Handler handler)
            : elementKind_(std::move(elementKind)), factory_(std::move(factory)),
              handler_(std::move(handler)), reuseIdentifier_(makeRegistrationIdentifier()),
              createdDuring_(requestingCollectionView()) {}

        const std::string &elementKind() const {
            return elementKind_;
        }

        const std::string &reuseIdentifier() const {
            return reuseIdentifier_;
        }

        private:
        friend class CollectionView;

        std::string elementKind_;
        Factory factory_;
        Handler handler_;
        std::string reuseIdentifier_;
        const CollectionView *createdDuring_ = nullptr;
    };

    // Dequeues, then runs the registration's handler.
    template <class Cell, class Item>
    std::shared_ptr<Cell> dequeueConfiguredReusableCell(
        const CellRegistration<Cell, Item> &registration, const IndexPath &indexPath, const Item &item
    ) {
        if (registration.createdDuring_ == this) {
            throw std::logic_error(
                "Attempted to dequeue a cell using a registration that was created inside "
                "cellForItemAtIndexPath or inside a CollectionViewDiffableDataSource cell provider. "
                "Registrations should be created up front and reused."
            );
        }
        if (!cellRegistrations_.count(registration.reuseIdentifier_)) {
            registerCell(registration.reuseIdentifier_, [factory = registration.factory_] {
                return factory();
            });
        }
        auto cell =
            std::static_pointer_cast<Cell>(dequeueReusableCell(registration.reuseIdentifier_, indexPath));
        if (registration.handler_) {
            registration.handler_(*cell, indexPath, item);
        }
        return cell;
    }

    template <class Supplementary>
    std::shared_ptr<Supplementary> dequeueConfiguredReusableSupplementary(
        const SupplementaryRegistration<Supplementary> &registration, const IndexPath &indexPath
    ) {
        if (registration.createdDuring_ == this) {
            throw std::logic_error(
                "Attempted to dequeue a supplementary view using a registration that was created inside "
                "viewForSupplementaryElementOfKind or inside a CollectionViewDiffableDataSource "
                "supplementary view provider. Registrations should be created up front and reused."
            );
        }
        const auto key = registration.elementKind_ + "/" + registration.reuseIdentifier_;
        if (!supplementaryRegistrations_.count(key)) {
            registerSupplementaryView(
                registration.elementKind_, registration.reuseIdentifier_, [factory = registration.factory_] {
                    return factory();
                }
            );
        }
        auto view = std::static_pointer_cast<Supplementary>(dequeueReusableSupplementaryView(
            registration.elementKind_, registration.reuseIdentifier_, indexPath
        ));
        if (registration.handler_) {
            registration.handler_(*view, registration.elementKind_, indexPath);
        }
        return view;
    }

    // MARK: Data

    void reloadData();

    size_t numberOfSections();

    size_t numberOfItemsInSection(size_t section);

    // MARK: Batch updates

    // Collects the changes made by `updates` and animates them together. The data source must
    // report the final counts once `updates` returns.
    void performBatchUpdates(const std::function<void()> &updates, UpdateCompletion completion = {});

    void insertSections(const std::vector<size_t> &sections);

    void deleteSections(const std::vector<size_t> &sections);

    void reloadSections(const std::vector<size_t> &sections);

    void moveSection(size_t section, size_t newSection);

    void insertItemsAtIndexPaths(const std::vector<IndexPath> &indexPaths);

    void deleteItemsAtIndexPaths(const std::vector<IndexPath> &indexPaths);

    void reloadItemsAtIndexPaths(const std::vector<IndexPath> &indexPaths);

    // Asks the data source for the existing cells again without replacing them.
    void reconfigureItemsAtIndexPaths(const std::vector<IndexPath> &indexPaths);

    void moveItemAtIndexPath(const IndexPath &indexPath, const IndexPath &newIndexPath);

    bool hasUncommittedUpdates() const;

    // MARK: Interactive movement

    bool beginInteractiveMovementForItemAtIndexPath(const IndexPath &indexPath);

    void updateInteractiveMovementTargetPosition(ipr::Point targetPosition);

    void endInteractiveMovement();

    void cancelInteractiveMovement();

    // MARK: Views and index paths

    std::shared_ptr<CollectionViewCell> cellForItemAtIndexPath(const IndexPath &indexPath);

    std::vector<std::shared_ptr<CollectionViewCell>> visibleCells() const;

    std::vector<IndexPath> indexPathsForVisibleItems() const;

    std::optional<IndexPath> indexPathForCell(const std::shared_ptr<CollectionViewCell> &cell) const;

    std::optional<IndexPath> indexPathForItemAtPoint(ipr::Point point);

    std::shared_ptr<CollectionReusableView>
    supplementaryViewForElementKind(const std::string &elementKind, const IndexPath &indexPath) const;

    std::vector<std::shared_ptr<CollectionReusableView>>
    visibleSupplementaryViewsOfKind(const std::string &elementKind) const;

    std::vector<IndexPath>
    indexPathsForVisibleSupplementaryElementsOfKind(const std::string &elementKind) const;

    std::optional<IndexPath>
    indexPathForSupplementaryView(const std::shared_ptr<CollectionReusableView> &view) const;

    std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForItemAtIndexPath(const IndexPath &indexPath);

    std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForSupplementaryElementOfKind(const std::string &elementKind, const IndexPath &indexPath);

    void
    scrollToItemAtIndexPath(const IndexPath &indexPath, CollectionViewScrollPosition position, bool animated);

    // MARK: Selection

    bool allowsSelection() const {
        return allowsSelection_;
    }

    void setAllowsSelection(bool allows);

    bool allowsMultipleSelection() const {
        return allowsMultipleSelection_;
    }

    void setAllowsMultipleSelection(bool allows);

    bool allowsSelectionDuringEditing() const {
        return allowsSelectionDuringEditing_;
    }

    void setAllowsSelectionDuringEditing(bool allows);

    bool allowsMultipleSelectionDuringEditing() const {
        return allowsMultipleSelectionDuringEditing_;
    }

    void setAllowsMultipleSelectionDuringEditing(bool allows);

    bool isEditing() const {
        return editing_;
    }

    void setEditing(bool editing);

    // Sorted by index path; UIKit returns an unordered array.
    std::vector<IndexPath> indexPathsForSelectedItems() const;

    // Programmatic changes do not call the delegate. A null index path deselects every item.
    void selectItemAtIndexPath(
        const std::optional<IndexPath> &indexPath, bool animated, CollectionViewScrollPosition position
    );

    void deselectItemAtIndexPath(const IndexPath &indexPath, bool animated);

    // MARK: Responder and view overrides

    void touchesBegan(const Touches &touches, const Event &event) override;

    void touchesMoved(const Touches &touches, const Event &event) override;

    void touchesEnded(const Touches &touches, const Event &event) override;

    void touchesCancelled(const Touches &touches, const Event &event) override;

    void setBounds(ipr::Rect bounds) override;

    void setFrame(ipr::Rect frame) override;

    // Setting either bounce explicitly keeps the layout from changing them.
    void setAlwaysBounceHorizontal(bool enabled) override;

    void setAlwaysBounceVertical(bool enabled) override;

    protected:
    void layoutSubviews() override;

    void didMoveToWindow() override;

    bool advanceAnimations(double timestamp) override;

    // Layouts that lay out within the safe area or margins, or read traits, are invalidated.
    void safeAreaInsetsDidChange() override;

    // The layout hears that the scroll view's layout adjustments changed.
    void layoutAdjustmentsDidChange() override;

    // A collection view counts as scrolling along its layout's axis even when its content fits.
    bool contentScrollsAlongXAxis() const override;

    bool contentScrollsAlongYAxis() const override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    public:
    // Passes the attribute to the visible views, mirrors the collection view and its background view again
    // and reloads.
    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    private:
    // The collection view mirrors again for its new effective direction.
    void layoutDirectionTraitDidChange();

    // The check UIKit inlines wherever the collection view adds or configures a view (its common
    // setup, reloadData, _addControlledSubview:..., the display configuration of cells and
    // supplementary views, dequeueing, the background view, layout changes and
    // _layoutDirectionTraitDidChange): a view whose effective direction is not the layout's
    // development direction mirrors when the layout wants right-to-left mirroring; a view in the
    // development direction stops mirroring.
    void updateFlipsHorizontalAxisForView(View &view) const;
    // Invalidates the layout with the intent when it has been prepared.
    void invalidateLayoutForEnvironmentChange(CollectionViewLayoutInvalidationIntent intent);

    // Tells the layout that the cell's fill changed. Highlighting or selecting an item without a displayed
    // cell tells it directly.
    void cellBackgroundChangedForSelectionOrHighlight(CollectionViewCell &cell);

    // Schedules a layout pass when a visible cell defers a configuration update outside an animation
    // scope, so CollectionView::layoutSubviews runs it before validating the layout.
    void cellNeedsConfigurationUpdate(const CollectionViewCell &cell);

    void itemBackgroundChanged(const IndexPath &indexPath);

    std::shared_ptr<detail::collectionView::CollectionViewContextMenuInteraction> contextMenuInteraction_;
    void updateSwipeActionController();

    std::shared_ptr<detail::list::SwipeActionController> swipeActions_;

    friend class CollectionReusableView;
    friend class CollectionViewCell;
    friend class CollectionViewLayout;
    friend class detail::collectionView::CollectionViewData;
    friend class detail::OrthogonalScrollerSectionController;
    friend class detail::diffable::CollectionViewDiffableDataSourceBase;
    friend class CollectionViewFlowLayout;
    friend class CollectionViewCompositionalLayout;

    // A layout's default bounces, unless the app set them.
    void setDefaultAlwaysBounce(bool vertical, bool horizontal);

    // Whether the app set a bounce.
    bool alwaysBounceSetExplicitly_ = false;

    struct Registration {
        CellFactory cellFactory_;
        ReusableViewFactory viewFactory_;
    };

    struct PrefetchState;
    struct InteractiveMovement;
    struct UpdateAnimationContext;

    // MARK: Registrations (CollectionView.cpp)

    // A reuse identifier unique to one registration (UIKit uses a UUID string).
    static std::string makeRegistrationIdentifier();

    // The collection view whose data source is providing a cell or supplementary view on this thread, or
    // null.
    static const CollectionView *requestingCollectionView();

    // MARK: Visible views (CollectionView.cpp)

    // Gives the layout its weak reference to the collection view once shared ownership exists.
    void attachLayoutIfNeeded();

    // Whether the data source is a CollectionViewDiffableDataSource (_isConnectedToDiffableDataSource).
    bool isConnectedToDiffableDataSource() const;

    // Runs `completion` on the next animation update, UIKit's dispatch_async to the main queue.
    void performAfterCurrentUpdate(std::function<void()> completion);

    // The data source's counts as displayed: during interactive movement the moving item is
    // displayed at its target (_dataSourceNumberOfItemsInSection:).
    size_t dataSourceNumberOfSections();

    size_t dataSourceNumberOfItemsInSection(size_t section);

    // _dataSourceIndexPathForPresentationIndexPath:.
    IndexPath dataSourceIndexPathForPresentationIndexPath(const IndexPath &indexPath) const;

    void setBoundsForLayout(ipr::Rect newBounds, const std::function<void()> &apply);

    void invalidateLayoutWithContext(const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context);

    void invalidateWithBlock(std::function<void()> block);

    void setNeedsVisibleCellsUpdate(bool needsUpdate, bool withLayoutAttributes);

    size_t updateVisibleCellsNow(bool createViews);

    // _visibleBounds: the bounds, merged with the previous pass's rect inside an animation scope.
    ipr::Rect visibleBounds() const;

    void setContentSizeFromLayout(ipr::Size size);

    void removeVisibleViews(const detail::collectionView::SubviewCollection &views);

    size_t createVisibleViews(const std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> &attributes);

    void updateLayoutAttributesForExistingVisibleViews();

    void processViewSpecificInvalidationsForVisibleViews();

    std::shared_ptr<CollectionReusableView>
    visibleViewForLayoutAttributes(const CollectionViewLayoutAttributes &attributes) const;

    std::shared_ptr<CollectionViewCell> createPreparedCell(
        const IndexPath &indexPath,
        const std::shared_ptr<CollectionViewLayoutAttributes> &attributes,
        bool notify
    );

    std::shared_ptr<CollectionReusableView>
    createPreparedSupplementaryView(const std::shared_ptr<CollectionViewLayoutAttributes> &attributes);

    std::shared_ptr<CollectionReusableView>
    createDecorationView(const std::shared_ptr<CollectionViewLayoutAttributes> &attributes);

    std::shared_ptr<CollectionReusableView>
    createView(const std::shared_ptr<CollectionViewLayoutAttributes> &attributes);

    std::shared_ptr<CollectionReusableView> dequeueReusableView(
        CollectionElementCategory category,
        const std::string &kind,
        const std::string &identifier,
        const IndexPath &indexPath
    );

    void applyLayoutAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &attributes,
        const std::shared_ptr<CollectionReusableView> &view,
        bool addingControlledSubview = true,
        bool forced = false
    );

    void addControlledSubview(
        const std::shared_ptr<CollectionReusableView> &view,
        const CollectionViewLayoutAttributes &attributes,
        bool forced
    );

    // The collection view, or the scroll view of the orthogonal section the element scrolls with.
    std::shared_ptr<View> controlledSubviewParent(const CollectionViewLayoutAttributes &attributes);

    // Creates, configures or removes the scroll views of orthogonal sections for the layout.
    void updateOrthogonalScrollViews();

    void enqueueViewForReuse(const std::shared_ptr<CollectionReusableView> &view);

    bool reuseCell(const std::shared_ptr<CollectionViewCell> &cell, bool notifyDidEndDisplaying);

    void reuseSupplementaryView(const std::shared_ptr<CollectionReusableView> &view);

    void reuseView(const std::shared_ptr<CollectionReusableView> &view, bool notifyDidEndDisplaying);

    void cacheOrReuseCell(const std::shared_ptr<CollectionViewCell> &cell, const IndexPath &indexPath);

    void configureCellForDisplay(const std::shared_ptr<CollectionViewCell> &cell, const IndexPath &indexPath);

    void configureSupplementaryViewForDisplay(const std::shared_ptr<CollectionReusableView> &view);

    void notifyWillDisplay(
        const std::shared_ptr<CollectionReusableView> &view, CollectionElementCategory category
    );

    void notifyDidEndDisplaying(const std::shared_ptr<CollectionReusableView> &view);

    void purgeReuseQueues();

    void reloadDataIfNeeded();

    void suspendReloads();

    void resumeReloads();

    void updateBackgroundView();

    // Self-sizing: asks a view for its preferred attributes and invalidates the layout with them.
    void checkForPreferredAttributes(
        const std::shared_ptr<CollectionReusableView> &view,
        const std::shared_ptr<CollectionViewLayoutAttributes> &attributes
    );

    // MARK: Updates (CollectionViewUpdates.cpp)

    void beginUpdates();

    void endUpdates();

    void setupCellAnimations();

    void endItemAnimations();

    void updateRowsAtIndexPaths(CollectionUpdateAction action, const std::vector<IndexPath> &indexPaths);

    void updateSections(CollectionUpdateAction action, const std::vector<size_t> &sections);

    void resetUpdateItemArrays();

    bool updateWithItems(
        const std::vector<CollectionViewUpdateItem> &items,
        const std::vector<CollectionViewUpdateItem> &layoutItems
    );

    void computeVisibleContentOffsetForUpdate();

    bool reviseNewContentOffsetForUpdate();

    void buildViewAnimations(UpdateAnimationContext &context, ipr::Rect visibleBounds);

    void updateAnimationDidStop(const std::shared_ptr<UpdateAnimationContext> &context, bool finished);

    void reconfigureItem(const IndexPath &indexPath);

    void reconfigureCell(const std::shared_ptr<CollectionViewCell> &cell, const IndexPath &indexPath);

    void fallBackToReloadData();

    // MARK: Selection (CollectionViewSelection.cpp)

    void selectItem(
        const std::optional<IndexPath> &indexPath,
        bool animated,
        CollectionViewScrollPosition position,
        bool notifyDelegate,
        bool deselectPrevious,
        bool performPrimaryAction
    );

    void deselectItem(const IndexPath &indexPath, bool animated, bool notifyDelegate);

    void deselectAll(bool animated, bool notifyDelegate);

    bool highlightItem(const IndexPath &indexPath, bool animated, bool notifyDelegate);

    void unhighlightItem(const IndexPath &indexPath, bool animated, bool notifyDelegate);

    void unhighlightAllItems();

    void userSelectItem(const IndexPath &indexPath);

    void cancelTouches();

    bool allowsEffectiveSelection() const;

    bool allowsEffectiveMultipleSelection() const;

    bool canPerformPrimaryAction(const IndexPath &indexPath);

    bool allowsEffectiveSelectionOrPrimaryAction(const IndexPath &indexPath);

    std::optional<IndexPath>
    selectableIndexPathForItemContainingHitView(const std::shared_ptr<View> &view) const;

    void validateSelectionIndexPath(const IndexPath &indexPath);

    void rebaseSelection(const detail::collectionView::CollectionViewUpdate &update);

    // MARK: Scrolling to items (CollectionViewSelection.cpp)

    ipr::Point
    contentOffsetForScrollingToItem(const IndexPath &indexPath, CollectionViewScrollPosition position);

    // MARK: Prefetching (CollectionViewPrefetching.cpp)

    bool prefetchingAllowed() const;

    void updatePrefetchedCells(bool canPrefetch);

    void resetPrefetchState();

    std::shared_ptr<CollectionViewCell>
    takePrefetchedCell(const IndexPath &indexPath, const CollectionViewLayoutAttributes &attributes);

    // MARK: Layout transitions (CollectionView.cpp)

    void transitionToLayout(
        std::shared_ptr<CollectionViewLayout> layout, bool animated, UpdateCompletion completion
    );

    std::weak_ptr<CollectionViewDataSource> dataSource_;
    std::weak_ptr<CollectionViewDataSourcePrefetching> prefetchDataSource_;
    std::shared_ptr<CollectionViewLayout> layout_;
    std::shared_ptr<View> backgroundView_;
    std::unique_ptr<detail::collectionView::CollectionViewData> collectionViewData_;
    std::unique_ptr<detail::collectionView::SubviewManager> subviewManager_;
    std::unique_ptr<detail::collectionView::CollectionViewUpdate> currentUpdate_;
    std::unique_ptr<PrefetchState> prefetch_;
    std::unique_ptr<InteractiveMovement> interactiveMovement_;
    std::unordered_map<std::string, Registration> cellRegistrations_;
    std::unordered_map<std::string, Registration> supplementaryRegistrations_;
    std::shared_ptr<detail::OrthogonalScrollerSectionController> orthogonalScrollerController_;

    // _visibleBounds of the previous visible-cells pass.
    ipr::Rect lastVisibleBounds_;
    ipr::Point lastLayoutOffset_;
    std::vector<std::function<void()>> invalidationBlocks_;
    std::set<IndexPath> invalidatedItemIndexPaths_;
    std::map<std::string, std::set<IndexPath>> invalidatedSupplementaryIndexPaths_;
    std::map<std::string, std::set<IndexPath>> invalidatedDecorationIndexPaths_;
    size_t reloadingSuspendedCount_ = 0;
    size_t updateVisibleCellsRecursionCount_ = 0;
    bool needsReload_ = true;
    bool reloading_ = false;
    bool reloadSkippedDuringSuspension_ = false;
    bool scheduledUpdateVisibleCells_ = false;
    bool scheduledUpdateVisibleCellLayoutAttributes_ = false;
    bool performingLayout_ = false;
    bool updatingVisibleCells_ = false;
    bool updatingLayout_ = false;
    bool requestingCellOrSupplementary_ = false;
    bool prefetchingEnabled_ = true;

    // Batch updates.
    size_t updateCount_ = 0;
    size_t updateAnimationCount_ = 0;
    bool updating_ = false;
    bool ignoreBatchUpdatesAndFallBackToReloadData_ = false;
    std::vector<CollectionViewUpdateItem> insertItems_;
    std::vector<CollectionViewUpdateItem> deleteItems_;
    std::vector<CollectionViewUpdateItem> reloadItems_;
    std::vector<CollectionViewUpdateItem> moveItems_;
    UpdateCompletion updateCompletionHandler_;
    std::shared_ptr<CollectionViewCell> cellBeingReconfigured_;
    std::optional<IndexPath> indexPathBeingReconfigured_;
    // Set while a diffable data source or interactive movement performs batch updates, which may call
    // the mutation methods (isPerformingInternalBatchUpdates).
    bool performingInternalBatchUpdates_ = false;
    bool doneFirstLayout_ = false;
    std::vector<std::function<void()>> pendingCompletions_;

    bool allowsSelection_ = true;
    bool allowsMultipleSelection_ = false;
    bool allowsSelectionDuringEditing_ = false;
    bool allowsMultipleSelectionDuringEditing_ = false;
    bool editing_ = false;
    std::set<IndexPath> selectedIndexPaths_;
    std::set<IndexPath> highlightedIndexPaths_;
    std::shared_ptr<Touch> currentTouch_;
    std::optional<IndexPath> pendingSelectionIndexPath_;
    // The layout's background last applied, so a color the app sets is never replaced.
    std::optional<Color> appliedLayoutBackground_;
};

} // namespace uiui
