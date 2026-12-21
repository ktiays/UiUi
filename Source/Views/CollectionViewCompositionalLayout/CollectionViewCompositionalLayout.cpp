//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionViewCompositionalLayout.h"
#include "Source/Views/CollectionViewList/Internal/ListBackgroundView.h"
#include "Source/Views/CollectionViewList/Internal/ListLayoutSection.h"
#include "Source/Views/CollectionViewList/Internal/ListSeparatorView.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include "Source/Views/CollectionViewCompositionalLayout/Internal/CompositionalLayoutSolver.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace uiui {

using namespace detail::compositionalLayout;
namespace geometry = detail::collectionView::geometry;

namespace {

Axis layoutAxisForDirection(CollectionViewScrollDirection direction) {
    return direction == CollectionViewScrollDirection::Vertical ? Axis::Vertical : Axis::Horizontal;
}

bool sizeDiffers(double a, double b, double scale) {
    return std::abs(a - b) >= 0.5 / scale;
}

} // namespace

CollectionViewCompositionalLayout::CollectionViewCompositionalLayout(
    std::shared_ptr<CollectionLayoutSection> section,
    CollectionViewCompositionalLayoutConfiguration configuration
)
    : configuration_(std::move(configuration)), sectionTemplate_(std::move(section)) {
    if (!sectionTemplate_) {
        throw std::invalid_argument("CollectionViewCompositionalLayout requires a section");
    }
    registerListDecorationViews();
}

CollectionViewCompositionalLayout::CollectionViewCompositionalLayout(
    SectionProvider sectionProvider, CollectionViewCompositionalLayoutConfiguration configuration
)
    : configuration_(std::move(configuration)), sectionProvider_(std::move(sectionProvider)) {
    if (!sectionProvider_) {
        throw std::invalid_argument("CollectionViewCompositionalLayout requires a section provider");
    }
    registerListDecorationViews();
}

CollectionViewCompositionalLayout::~CollectionViewCompositionalLayout() = default;

const CollectionLayoutListConfiguration *
CollectionViewCompositionalLayout::listConfigurationForSection(size_t index) const {
    if (!solver_ || index >= solver_->numberOfSections()) {
        return nullptr;
    }
    const auto section =
        std::dynamic_pointer_cast<detail::list::ListLayoutSection>(solver_->sectionSolution(index).section());
    return section ? &section->configuration() : nullptr;
}

void CollectionViewCompositionalLayout::registerListDecorationViews() {
    registerDecorationViewClass<detail::list::ListBackgroundView>(detail::list::backgroundElementKind);
    registerDecorationViewClass<detail::list::ListSeparatorView>(detail::list::topSeparatorElementKind);
    registerDecorationViewClass<detail::list::ListSeparatorView>(detail::list::bottomSeparatorElementKind);
}

std::shared_ptr<CollectionViewCompositionalLayout>
CollectionViewCompositionalLayout::list(CollectionLayoutListConfiguration configuration) {
    // Every section is a list section with the configuration.
    auto layout = std::make_shared<CollectionViewCompositionalLayout>(
        [configuration](size_t, const CollectionLayoutEnvironment &environment) {
            return CollectionLayoutSection::list(configuration, environment);
        }
    );
    layout->listBackgroundColor_ = configuration.backgroundColor.value_or(
        detail::list::defaultBackgroundColor(configuration.appearance)
    );
    return layout;
}

std::optional<Color> CollectionViewCompositionalLayout::defaultBackgroundColor() const {
    return listBackgroundColor_;
}

void CollectionViewCompositionalLayout::setConfiguration(
    CollectionViewCompositionalLayoutConfiguration configuration
) {
    configuration_ = std::move(configuration);
    updateCollectionViewForScrollDirection();
    needsFullResolve_ = true;
    invalidateLayout();
}

void CollectionViewCompositionalLayout::setCollectionView(
    const std::shared_ptr<CollectionView> &collectionView
) {
    CollectionViewLayout::setCollectionView(collectionView);
    updateCollectionViewForScrollDirection();
}

void CollectionViewCompositionalLayout::updateCollectionViewForScrollDirection() {
    // The view always bounces along the scroll direction by default
    // (_setDefaultAlwaysBounceVertical:horizontal:); UiUi derives the content's scroll axis
    // (_setContentScrollsAlongYAxis:) from layoutAxis.
    if (const auto view = collectionView()) {
        const bool vertical = configuration_.scrollDirection == CollectionViewScrollDirection::Vertical;
        view->setDefaultAlwaysBounce(vertical, !vertical);
    }
}

// MARK: - Solving

ipr::Rect CollectionViewCompositionalLayout::visibleRect() const {
    const auto view = collectionView();
    if (!view) {
        return {};
    }
    const auto inset = view->adjustedContentInset();
    return geometry::inset(view->bounds(), inset.top_, inset.left_, inset.bottom_, inset.right_);
}

void CollectionViewCompositionalLayout::fullResolve() {
    const auto view = collectionView();
    if (!view) {
        return;
    }
    // The layout solves right to left once the collection view does; the solver itself runs left to
    // right, and the collection view mirrors the solution (below).
    if (!layoutRTL_ &&
        view->effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft) {
        layoutRTL_ = true;
    }
    const auto bounds = view->bounds();
    const Axis axis = layoutAxisForDirection(configuration_.scrollDirection);
    // _containerFromCollectionView: the collection view's content inset is not part of the container; the
    // safe area and margins are reference insets. The safe area's left and right become leading and
    // trailing for the view's effective direction; the margins are directional. A view rendered mirrored
    // swaps leading and trailing of every inset again, so they describe its own, mirrored space.
    const bool rightToLeft =
        view->effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    const bool mirrored = view->isRenderedHorizontallyFlipped();
    const auto directional = [&](double top, double left, double bottom, double right) {
        const bool swaps = rightToLeft != mirrored;
        return DirectionalEdgeInsets{top, swaps ? right : left, bottom, swaps ? left : right};
    };
    const auto safeArea = view->safeAreaInsets();
    ContentInsetsEnvironment environment;
    environment.reference = configuration_.contentInsetsReference;
    environment.safeArea = directional(safeArea.top, safeArea.left, safeArea.bottom, safeArea.right);
    const auto margins = view->layoutMargins();
    environment.layoutMargins = directional(margins.top, margins.left, margins.bottom, margins.right);
    // The readable content guide narrows the margins horizontally.
    const auto readable = view->readableContentFrame();
    environment.readableContent = directional(
        margins.top,
        readable.origin.x,
        margins.bottom,
        std::max(0.0, bounds.size.width - readable.origin.x - readable.size.width)
    );

    LayoutSolveInput input;
    input.containerSize = bounds.size;
    input.insetsEnvironment = environment;
    input.traits = view->traitCollection();
    input.layoutAxis = axis;
    input.displayScale = displayScale();
    input.interSectionSpacing = configuration_.interSectionSpacing;
    input.globalSupplementaryItems = configuration_.boundarySupplementaryItems;

    // The section provider sees the collection view's size less the reference insets across the scroll
    // axis.
    const auto referenceInsets = environment.effectiveInsets(configuration_.contentInsetsReference, axis);
    CollectionLayoutEnvironment layoutEnvironment;
    layoutEnvironment.container.contentSize = {
        std::max(0.0, bounds.size.width - referenceInsets.leading - referenceInsets.trailing),
        std::max(0.0, bounds.size.height - referenceInsets.top - referenceInsets.bottom),
    };
    layoutEnvironment.traitCollection = input.traits;
    layoutEnvironment.layoutMargins = environment.layoutMargins;
    layoutEnvironment.safeArea = environment.safeArea;
    layoutEnvironment.wantsCollapsedTopSpacing = view->shouldAdjustLayoutToCollapseTopSpacing();
    const size_t sectionCount = numberOfSections();
    input.sections.reserve(sectionCount);
    input.itemCounts.reserve(sectionCount);
    bool hasSwipeActions = false;
    for (size_t index = 0; index < sectionCount; ++index) {
        const size_t count = numberOfItemsInSection(index);
        layoutEnvironment.sectionIndex = index;
        layoutEnvironment.sectionCount = sectionCount;
        auto section = sectionAtIndex(index, layoutEnvironment);
        if (!section) {
            if (count > 0) {
                throw std::logic_error(
                    "CollectionViewCompositionalLayout section provider returned null for a section with "
                    "items"
                );
            }
            section = CollectionLayoutSection::make(
                CollectionLayoutGroup::horizontal(
                    {CollectionLayoutDimension::fractionalWidth(1), CollectionLayoutDimension::absolute(1)},
                    {CollectionLayoutItem::make(
                        {CollectionLayoutDimension::fractionalWidth(1),
                         CollectionLayoutDimension::fractionalHeight(1)}
                    )}
                )
            );
        }
        if (!hasSwipeActions) {
            if (const auto list = std::dynamic_pointer_cast<detail::list::ListLayoutSection>(section)) {
                const auto &config = list->configuration();
                hasSwipeActions = config.leadingSwipeActionsConfigurationProvider ||
                                  config.trailingSwipeActionsConfigurationProvider;
            }
        }
        input.sections.push_back(std::move(section));
        input.itemCounts.push_back(count);
    }
    input.preferredItemSize = [this](const IndexPath &indexPath) -> std::optional<ipr::Size> {
        const auto found = preferredItemSizes_.find(indexPath);
        return found == preferredItemSizes_.end() ? std::nullopt : std::optional{found->second};
    };
    input.preferredSupplementarySize =
        [this](const std::string &kind, const IndexPath &indexPath) -> std::optional<ipr::Size> {
        const auto found = preferredSupplementarySizes_.find({kind, indexPath});
        return found == preferredSupplementarySizes_.end() ? std::nullopt : std::optional{found->second};
    };
    if (!solver_) {
        solver_ = std::make_unique<CompositionalLayoutSolver>();
    }
    solver_->solve(input);
    hasSwipeActions_ = hasSwipeActions;
    // Orthogonal offsets are state the next solution keeps for sections that still scroll.
    std::erase_if(orthogonalOffsets_, [&](const auto &entry) {
        return entry.first >= solver_->numberOfSections() ||
               !solver_->sectionSolution(entry.first).isOrthogonal();
    });
    solvedBounds_ = bounds;
    needsFullResolve_ = false;
    mutatedAttributes_.clear();
    solver_->updatePinnedItems(visibleRect());
    updateVisibleItems(visibleRect());
    if (layoutRTL_) {
        setWantsRightToLeftHorizontalMirroringIfNeeded(true);
        view->setFlipsHorizontalAxis(true);
    }
}

UserInterfaceLayoutDirection CollectionViewCompositionalLayout::developmentLayoutDirection() const {
    // Compositional layouts default to left-to-right development direction.
    return UserInterfaceLayoutDirection::LeftToRight;
}

void CollectionViewCompositionalLayout::resolveIfNeeded() {
    const auto view = collectionView();
    if (!view) {
        return;
    }
    const auto size = view->bounds().size;
    // _viewBoundsPermitsLayout.
    if ((needsFullResolve_ || !solver_) && size.width * size.height > 0) {
        fullResolve();
    }
}

std::shared_ptr<CollectionLayoutSection> CollectionViewCompositionalLayout::sectionAtIndex(
    size_t section, const CollectionLayoutEnvironment &environment
) const {
    return sectionProvider_ ? sectionProvider_(section, environment) : sectionTemplate_;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewCompositionalLayout::makeAttributes(const SolvedElement &element) const {
    const auto mutated = mutatedAttributes_.find({element.category, element.elementKind, element.indexPath});
    if (mutated != mutatedAttributes_.end()) {
        return mutated->second->copy();
    }
    // _validatedRoundedFrame:: x, y, width and height round independently.
    const auto &frame = element.frame;
    if (!geometry::isFinite(frame)) {
        throw std::logic_error("CollectionViewCompositionalLayout computed a non-finite frame");
    }
    const double scale = displayScale();
    // Pixel values within floating-point noise of a half pixel round as the half pixel does: the order
    // of the solver's additions must not decide the pixel.
    const auto round = [&](double value) {
        const double pixels = std::round(value * scale * 1e6) / 1e6;
        return std::round(pixels) / scale;
    };
    std::shared_ptr<CollectionViewLayoutAttributes> attributes;
    switch (element.category) {
        case CollectionElementCategory::Cell:
            attributes = CollectionViewLayoutAttributes::forCell(element.indexPath);
            break;
        case CollectionElementCategory::SupplementaryView:
            attributes =
                CollectionViewLayoutAttributes::forSupplementaryView(element.elementKind, element.indexPath);
            break;
        case CollectionElementCategory::DecorationView:
            attributes =
                CollectionViewLayoutAttributes::forDecorationView(element.elementKind, element.indexPath);
            break;
    }
    attributes->setFrame(
        {round(frame.origin.x), round(frame.origin.y), round(frame.size.width), round(frame.size.height)}
    );
    attributes->setZIndex(element.zIndex);
    const auto &input = solver_->input();
    const auto section = element.indexPath.section;
    if (section < input.sections.size() && input.sections[section]) {
        CollectionLayoutInteractionState state;
        state.hasBackgroundFill = [this](const IndexPath &indexPath) {
            return itemHasBackgroundFill(indexPath);
        };
        state.preferredSeparatorInsets = [this](const IndexPath &indexPath) {
            const auto found = preferredSeparatorInsets_.find(indexPath);
            return found == preferredSeparatorInsets_.end() ? std::nullopt : std::optional(found->second);
        };
        input.sections[section]->enrichLayoutAttributes(*attributes, input.itemCounts[section], state);
    }
    return attributes;
}

// MARK: - CollectionViewLayout

void CollectionViewCompositionalLayout::prepareLayout() {
    CollectionViewLayout::prepareLayout();
    resolveIfNeeded();
}

ipr::Size CollectionViewCompositionalLayout::collectionViewContentSize() {
    // _computeAndUpdateAdjustedContentFrame: never narrower than the collection view across the scroll
    // axis.
    resolveIfNeeded();
    const auto view = collectionView();
    if (!solver_ || !view) {
        return {};
    }
    auto size = solver_->contentSize();
    const auto bounds = view->bounds().size;
    if (configuration_.scrollDirection == CollectionViewScrollDirection::Vertical) {
        size.width = std::max(size.width, bounds.width);
    } else {
        size.height = std::max(size.height, bounds.height);
    }
    return size;
}

std::vector<std::shared_ptr<CollectionViewLayoutAttributes>>
CollectionViewCompositionalLayout::layoutAttributesForElementsInRect(ipr::Rect rect) {
    resolveIfNeeded();
    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>> result;
    if (!solver_ || geometry::isEmpty(rect)) {
        return result;
    }
    const auto elements = solver_->queryElements(rect, orthogonalOffsets_);
    result.reserve(elements.size());
    for (const auto &element : elements) {
        result.push_back(makeAttributes(element));
    }
    return result;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewCompositionalLayout::layoutAttributesForItemAtIndexPath(const IndexPath &indexPath) {
    resolveIfNeeded();
    if (!solver_) {
        return nullptr;
    }
    const auto element = solver_->item(indexPath);
    return element ? makeAttributes(*element) : nullptr;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewCompositionalLayout::layoutAttributesForSupplementaryViewOfKind(
    const std::string &elementKind, const IndexPath &indexPath
) {
    resolveIfNeeded();
    if (!solver_) {
        return nullptr;
    }
    const auto element = solver_->supplementary(elementKind, indexPath);
    return element ? makeAttributes(*element) : nullptr;
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewCompositionalLayout::layoutAttributesForDecorationViewOfKind(
    const std::string &elementKind, const IndexPath &indexPath
) {
    resolveIfNeeded();
    if (!solver_) {
        return nullptr;
    }
    const auto element = solver_->decoration(elementKind, indexPath);
    return element ? makeAttributes(*element) : nullptr;
}

// MARK: - Invalidation

void CollectionViewCompositionalLayout::invalidateElements(
    CollectionViewLayoutInvalidationContext &context, const std::vector<ElementKey> &elements
) {
    for (const auto &element : elements) {
        switch (element.category) {
            case CollectionElementCategory::Cell:
                context.invalidateItemsAtIndexPaths({element.indexPath});
                break;
            case CollectionElementCategory::SupplementaryView:
                context.invalidateSupplementaryElementsOfKind(element.kind, {element.indexPath});
                break;
            case CollectionElementCategory::DecorationView:
                context.invalidateDecorationElementsOfKind(element.kind, {element.indexPath});
                break;
        }
    }
}

void CollectionViewCompositionalLayout::invalidateLayoutWithContext(
    const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context
) {
    using Intent = CollectionViewLayoutInvalidationIntent;
    const auto view = collectionView();
    if (!view || !solver_ || needsFullResolve_) {
        CollectionViewLayout::invalidateLayoutWithContext(context);
        return;
    }
    const auto size = view->bounds().size;
    if (size.width * size.height <= 0) {
        needsFullResolve_ = true;
        CollectionViewLayout::invalidateLayoutWithContext(context);
        return;
    }
    const auto intent = context->intent();
    if (intent == Intent::Update) {
        shiftPreferredSizes(context->updateItems());
        previousSolver_ = std::make_unique<CompositionalLayoutSolver>(*solver_);
        needsFullResolve_ = true;
    } else if (context->invalidateEverything() || context->invalidateDataSourceCounts()) {
        if (context->invalidateDataSourceCounts()) {
            preferredItemSizes_.clear();
            preferredSupplementarySizes_.clear();
            preferredSeparatorInsets_.clear();
        }
        needsFullResolve_ = true;
    } else {
        switch (intent) {
            case Intent::OriginChange:
            case Intent::OrthogonalScrolling:
            case Intent::DeferredWork:
            case Intent::SwipeActions:
            case Intent::CellBackgroundChange:
                break;
            default:
                needsFullResolve_ = true;
                break;
        }
    }
    if (!needsFullResolve_) {
        // _solveForPinnedSupplementaryItemsIfNeededWithContext:.
        if (solver_->hasPinnedItems()) {
            for (const auto &[kind, indexPaths] : solver_->updatePinnedItems(visibleRect())) {
                context->invalidateSupplementaryElementsOfKind(kind, indexPaths);
            }
        }
        if (intent == Intent::OriginChange && hasVisibleItemsHandlers()) {
            invalidateElements(*context, updateVisibleItems(visibleRect()));
        }
    }
    CollectionViewLayout::invalidateLayoutWithContext(context);
}

bool CollectionViewCompositionalLayout::shouldInvalidateLayoutForBoundsChange(ipr::Rect newBounds) {
    if (!solver_ || needsFullResolve_) {
        return true;
    }
    if (solver_->hasPinnedItems() || hasVisibleItemsHandlers()) {
        return true;
    }
    Axis changed = Axis::Neither;
    if (newBounds.size.width != solvedBounds_.size.width) {
        changed |= Axis::Horizontal;
    }
    if (newBounds.size.height != solvedBounds_.size.height) {
        changed |= Axis::Vertical;
    }
    return (changed & solver_->containerSizeDependentAxes()) != Axis::Neither;
}

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewCompositionalLayout::invalidationContextForBoundsChange(ipr::Rect newBounds) {
    // The collection view sets the scroll or size intent.
    return CollectionViewLayout::invalidationContextForBoundsChange(newBounds);
}

bool CollectionViewCompositionalLayout::shouldInvalidateLayoutForPreferredLayoutAttributes(
    const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
    const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
) {
    // The measured size is recorded for the estimated axes.
    if (!solver_) {
        return false;
    }
    std::optional<SolvedElement> element;
    const auto &indexPath = originalAttributes->indexPath();
    switch (originalAttributes->representedElementCategory()) {
        case CollectionElementCategory::Cell:
            element = solver_->item(indexPath);
            break;
        case CollectionElementCategory::SupplementaryView:
            element = solver_->supplementary(originalAttributes->representedElementKind(), indexPath);
            break;
        case CollectionElementCategory::DecorationView:
            return false;
    }
    if (!element || (!element->estimatedWidth && !element->estimatedHeight)) {
        return false;
    }
    const auto preferred = preferredAttributes->size();
    if (preferred.width <= 0 || preferred.height <= 0) {
        throw std::logic_error(
            "CollectionViewCompositionalLayout received an empty preferred size from a self-sizing view"
        );
    }
    const auto original = originalAttributes->size();
    const double scale = displayScale();
    const bool changed = (element->estimatedWidth && sizeDiffers(preferred.width, original.width, scale)) ||
                         (element->estimatedHeight && sizeDiffers(preferred.height, original.height, scale));
    if (element->category != CollectionElementCategory::Cell) {
        preferredSupplementarySizes_[{element->elementKind, indexPath}] = preferred;
        return changed;
    }
    preferredItemSizes_[indexPath] = preferred;
    // A list cell prefers the insets of its separators, from its text to its trailing margin
    // (_separatorInsetsFromPrimaryTextLayoutFrameWithDefaultInsets:).
    const auto &list = preferredAttributes->listAttributes();
    if (list && list->preferredSeparatorInsets) {
        const auto found = preferredSeparatorInsets_.find(indexPath);
        if (found == preferredSeparatorInsets_.end() || found->second != *list->preferredSeparatorInsets) {
            preferredSeparatorInsets_[indexPath] = *list->preferredSeparatorInsets;
            return true;
        }
    }
    return changed;
}

std::shared_ptr<CollectionViewLayoutInvalidationContext>
CollectionViewCompositionalLayout::invalidationContextForPreferredLayoutAttributes(
    const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
    const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
) {
    // ResolveForInvalidatedPreferredAttributes:scrollOffset:visibleRect:: an element that grows or shrinks
    // above the visible rect moves the content offset with it, so what is on screen stays.
    auto context = CollectionViewLayout::invalidationContextForPreferredLayoutAttributes(
        preferredAttributes, originalAttributes
    );
    const auto &indexPath = originalAttributes->indexPath();
    if (originalAttributes->representedElementCategory() == CollectionElementCategory::Cell) {
        context->invalidateItemsAtIndexPaths({indexPath});
        invalidateItemDecorations(*context, {indexPath});
    } else {
        context->invalidateSupplementaryElementsOfKind(
            originalAttributes->representedElementKind(), {indexPath}
        );
    }
    const auto visible = visibleRect();
    const auto frame = originalAttributes->frame();
    if (configuration_.scrollDirection == CollectionViewScrollDirection::Vertical) {
        if (geometry::maxY(frame) <= geometry::minY(visible) && geometry::minY(visible) > 0) {
            context->setContentOffsetAdjustment({0, preferredAttributes->size().height - frame.size.height});
        }
    } else if (geometry::maxX(frame) <= geometry::minX(visible) && geometry::minX(visible) > 0) {
        context->setContentOffsetAdjustment({preferredAttributes->size().width - frame.size.width, 0});
    }
    return context;
}

void CollectionViewCompositionalLayout::invalidateItemDecorations(
    CollectionViewLayoutInvalidationContext &context, const std::vector<IndexPath> &indexPaths
) const {
    if (!solver_) {
        return;
    }
    for (const auto &indexPath : indexPaths) {
        if (indexPath.section >= solver_->numberOfSections()) {
            continue;
        }
        for (const auto &decoration :
             solver_->sectionSolution(indexPath.section).section()->itemDecorations()) {
            context.invalidateDecorationElementsOfKind(decoration.elementKind, {indexPath});
        }
    }
}

void CollectionViewCompositionalLayout::scrollViewLayoutAdjustmentsChanged() {
    // When a section depends on the adjustments, the layout invalidates with intent 13.
    if (!solver_) {
        return;
    }
    bool depends = false;
    for (size_t section = 0; section < solver_->numberOfSections() && !depends; ++section) {
        const auto &definition = solver_->sectionSolution(section).section();
        depends = definition && definition->shouldInvalidateForScrollViewLayoutAdjustmentsChange();
    }
    if (!depends) {
        return;
    }
    auto context = makeInvalidationContext();
    context->intent_ = CollectionViewLayoutInvalidationIntent::ScrollViewAdjustments;
    invalidateLayoutWithContext(context);
}

void CollectionViewCompositionalLayout::cellBackgroundChangedAtIndexPath(const IndexPath &indexPath) {
    // The separators of the row and of the previous row of the same section, those items and every
    // selected item. The attributes are computed again in the next layout pass.
    if (!solver_ || needsFullResolve_ || indexPath.section >= solver_->numberOfSections() ||
        solver_->sectionSolution(indexPath.section).section()->itemDecorations().empty()) {
        return;
    }
    const auto view = collectionView();
    if (!view) {
        return;
    }
    std::vector<IndexPath> rows{indexPath};
    if (indexPath.item > 0 && indexPath.item != IndexPath::NotFound) {
        rows.push_back({indexPath.section, indexPath.item - 1});
    }
    auto context = makeInvalidationContext();
    invalidateItemDecorations(*context, rows);
    auto items = rows;
    const auto selected = view->indexPathsForSelectedItems();
    items.insert(items.end(), selected.begin(), selected.end());
    context->invalidateItemsAtIndexPaths(items);
    context->intent_ = CollectionViewLayoutInvalidationIntent::CellBackgroundChange;
    invalidateLayoutUsingContext(context);
}

// MARK: - Updates

void CollectionViewCompositionalLayout::shiftPreferredSizes(
    const std::vector<CollectionViewUpdateItem> &updateItems
) {
    // Measured sizes follow their items across deletes and inserts; moved and reloaded items are measured
    // again.
    const auto shift = [&](auto &sizes, auto indexPathOf, auto withIndexPath) {
        for (const auto &item : updateItems) {
            const auto action = item.updateAction();
            if (action == CollectionUpdateAction::Move || action == CollectionUpdateAction::Reload) {
                for (const auto &path : {item.indexPathBeforeUpdate(), item.indexPathAfterUpdate()}) {
                    if (!path) {
                        continue;
                    }
                    std::erase_if(sizes, [&](const auto &entry) {
                        const auto &indexPath = indexPathOf(entry.first);
                        return item.isSectionOperation() ? indexPath.section == path->section
                                                         : indexPath == *path;
                    });
                }
                continue;
            }
            if (action != CollectionUpdateAction::Delete && action != CollectionUpdateAction::Insert) {
                continue;
            }
            const bool deleting = action == CollectionUpdateAction::Delete;
            const auto target = deleting ? *item.indexPathBeforeUpdate() : *item.indexPathAfterUpdate();
            std::remove_reference_t<decltype(sizes)> shifted;
            for (const auto &[key, size] : sizes) {
                auto indexPath = indexPathOf(key);
                if (item.isSectionOperation()) {
                    if (deleting && indexPath.section == target.section) {
                        continue;
                    }
                    if (indexPath.section > target.section ||
                        (!deleting && indexPath.section == target.section)) {
                        indexPath.section = deleting ? indexPath.section - 1 : indexPath.section + 1;
                    }
                } else if (
                    indexPath.section == target.section && indexPath.item != IndexPath::NotFound &&
                    indexPath.item >= target.item
                ) {
                    if (deleting && indexPath.item == target.item) {
                        continue;
                    }
                    indexPath.item = deleting ? indexPath.item - 1 : indexPath.item + 1;
                }
                shifted.emplace(withIndexPath(key, indexPath), size);
            }
            sizes = std::move(shifted);
        }
    };
    shift(
        preferredItemSizes_,
        [](const IndexPath &key) -> const IndexPath & { return key; },
        [](const IndexPath &, const IndexPath &indexPath) { return indexPath; }
    );
    shift(
        preferredSeparatorInsets_,
        [](const IndexPath &key) -> const IndexPath & { return key; },
        [](const IndexPath &, const IndexPath &indexPath) { return indexPath; }
    );
    shift(
        preferredSupplementarySizes_,
        [](const std::pair<std::string, IndexPath> &key) -> const IndexPath & { return key.second; },
        [](const std::pair<std::string, IndexPath> &key, const IndexPath &indexPath) {
            return std::pair{key.first, indexPath};
        }
    );
}

void CollectionViewCompositionalLayout::prepareForCollectionViewUpdates(
    const std::vector<CollectionViewUpdateItem> &updateItems
) {
    CollectionViewLayout::prepareForCollectionViewUpdates(updateItems);
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewCompositionalLayout::initialLayoutAttributesForAppearingItemAtIndexPath(
    const IndexPath &indexPath
) {
    // An item that existed before the update appears from its pre-update frame.
    if (previousSolver_) {
        if (const auto initial = initialIndexPathForFinalIndexPath(indexPath)) {
            if (const auto previous = previousSolver_->item(*initial)) {
                if (auto attributes = layoutAttributesForItemAtIndexPath(indexPath)) {
                    auto result = attributes->copy();
                    auto element = *previous;
                    element.indexPath = indexPath;
                    result->setFrame(makeAttributes(element)->frame());
                    return result;
                }
            }
        }
    }
    return CollectionViewLayout::initialLayoutAttributesForAppearingItemAtIndexPath(indexPath);
}

// MARK: - Layout properties

CollectionViewLayoutAxis CollectionViewCompositionalLayout::layoutAxis() const {
    return configuration_.scrollDirection == CollectionViewScrollDirection::Vertical
               ? CollectionViewLayoutAxis::Vertical
               : CollectionViewLayoutAxis::Horizontal;
}

bool CollectionViewCompositionalLayout::estimatesSizes() const {
    if (!solver_) {
        return false;
    }
    for (const auto &item : configuration_.boundarySupplementaryItems) {
        if (item->layoutSize().widthDimension.isEstimated() ||
            item->layoutSize().heightDimension.isEstimated()) {
            return true;
        }
    }
    for (size_t section = 0; section < solver_->numberOfSections(); ++section) {
        if (solver_->sectionSolution(section).isEstimated()) {
            return true;
        }
    }
    return false;
}

bool CollectionViewCompositionalLayout::constrainsWidthForSelfSizing(
    const CollectionViewLayoutAttributes &attributes
) const {
    // PrepareForPreferredAttributesQueryForView:withLayoutAttributes:: estimated axes are free, the others
    // fixed.
    if (!solver_) {
        return true;
    }
    std::optional<SolvedElement> element;
    if (attributes.representedElementCategory() == CollectionElementCategory::Cell) {
        element = solver_->item(attributes.indexPath());
    } else if (attributes.representedElementCategory() == CollectionElementCategory::SupplementaryView) {
        element = solver_->supplementary(attributes.representedElementKind(), attributes.indexPath());
    }
    return !element || !element->estimatedWidth;
}

bool CollectionViewCompositionalLayout::constrainsHeightForSelfSizing(
    const CollectionViewLayoutAttributes &attributes
) const {
    if (!solver_) {
        return true;
    }
    std::optional<SolvedElement> element;
    if (attributes.representedElementCategory() == CollectionElementCategory::Cell) {
        element = solver_->item(attributes.indexPath());
    } else if (attributes.representedElementCategory() == CollectionElementCategory::SupplementaryView) {
        element = solver_->supplementary(attributes.representedElementKind(), attributes.indexPath());
    }
    return !element || !element->estimatedHeight;
}

bool CollectionViewCompositionalLayout::supplementaryElementKindFollowsItems(
    const std::string &elementKind
) const {
    // Item supplementary items are indexed like the items they are attached to.
    if (!solver_) {
        return false;
    }
    for (size_t section = 0; section < solver_->numberOfSections(); ++section) {
        const auto &kinds = solver_->sectionSolution(section).itemSupplementaryKinds();
        if (std::find(kinds.begin(), kinds.end(), elementKind) != kinds.end()) {
            return true;
        }
    }
    return false;
}

// MARK: - Visible items handlers

bool CollectionViewCompositionalLayout::hasVisibleItemsHandlers() const {
    if (!solver_) {
        return false;
    }
    for (size_t section = 0; section < solver_->numberOfSections(); ++section) {
        if (solver_->sectionSolution(section).section()->visibleItemsInvalidationHandler()) {
            return true;
        }
    }
    return false;
}

std::vector<CollectionViewCompositionalLayout::ElementKey>
CollectionViewCompositionalLayout::updateVisibleItems(ipr::Rect visibleBounds) {
    std::vector<ElementKey> changed;
    for (const auto &[key, attributes] : mutatedAttributes_) {
        changed.push_back(key);
    }
    mutatedAttributes_.clear();
    if (!hasVisibleItemsHandlers()) {
        return changed;
    }
    const auto view = collectionView();
    const auto elements = solver_->queryElements(visibleBounds, orthogonalOffsets_);
    std::map<ElementKey, std::shared_ptr<CollectionViewLayoutAttributes>> mutated;
    for (size_t section = 0; section < solver_->numberOfSections(); ++section) {
        const auto &solution = solver_->sectionSolution(section);
        const auto &handler = solution.section()->visibleItemsInvalidationHandler();
        if (!handler) {
            continue;
        }
        std::vector<CollectionLayoutVisibleItem> items;
        for (const auto &element : elements) {
            if (element.indexPath.item != IndexPath::NotFound && element.indexPath.section == section) {
                items.emplace_back(makeAttributes(element));
            }
        }
        auto offset = visibleBounds.origin;
        if (solution.isOrthogonal()) {
            const auto found = orthogonalOffsets_.find(section);
            if (found != orthogonalOffsets_.end()) {
                offset.x += found->second.x;
                offset.y += found->second.y;
            }
        }
        CollectionLayoutEnvironment environment;
        environment.container.contentSize = visibleBounds.size;
        if (view) {
            environment.traitCollection = view->traitCollection();
        }
        handler(items, offset, environment);
        // Estimated sections ignore the mutations, as UIKit does.
        if (solution.isEstimated()) {
            continue;
        }
        for (const auto &item : items) {
            if (!item.isDirty()) {
                continue;
            }
            const auto &attributes = item.attributes();
            ElementKey key{
                attributes->representedElementCategory(),
                attributes->representedElementKind(),
                attributes->indexPath()
            };
            mutated[key] = attributes;
            changed.push_back(key);
        }
    }
    mutatedAttributes_ = std::move(mutated);
    std::sort(changed.begin(), changed.end());
    changed.erase(std::unique(changed.begin(), changed.end()), changed.end());
    return changed;
}

// MARK: - Orthogonal sections

bool CollectionViewCompositionalLayout::hasOrthogonalScrollingSections() const {
    return solver_ && solver_->hasOrthogonalSections();
}

std::vector<detail::OrthogonalSectionDescriptor>
CollectionViewCompositionalLayout::orthogonalSectionDescriptors() const {
    using Behavior = CollectionLayoutSectionOrthogonalScrollingBehavior;
    using Bounce = CollectionLayoutSectionOrthogonalScrollingProperties::Bounce;
    std::vector<detail::OrthogonalSectionDescriptor> descriptors;
    if (!solver_) {
        return descriptors;
    }
    const double scale = displayScale();
    const auto round = [&](ipr::Rect rect) {
        return ipr::Rect{
            geometry::roundToScale(rect.origin.x, scale),
            geometry::roundToScale(rect.origin.y, scale),
            geometry::roundToScale(rect.size.width, scale),
            geometry::roundToScale(rect.size.height, scale),
        };
    };
    for (size_t section = 0; section < solver_->numberOfSections(); ++section) {
        const auto &solution = solver_->sectionSolution(section);
        if (!solution.isOrthogonal()) {
            continue;
        }
        const auto &layoutSection = *solution.section();
        const auto behavior = layoutSection.orthogonalScrollingBehavior();
        const auto &properties = layoutSection.orthogonalScrollingProperties();
        detail::OrthogonalSectionDescriptor descriptor;
        descriptor.section = section;
        descriptor.horizontal = solution.solverAxis() == Axis::Horizontal;
        descriptor.scrollViewFrame = round(solver_->orthogonalScrollViewFrame(section));
        descriptor.contentFrame = round(solver_->orthogonalContentFrame(section));
        descriptor.decelerationRate = properties.decelerationRate < 0 ? 0.998 : properties.decelerationRate;
        descriptor.bounces = properties.bounce != Bounce::Never;
        descriptor.alwaysBounce = properties.bounce == Bounce::Always;
        descriptor.pagingEnabled = behavior == Behavior::Paging || behavior == Behavior::GroupPaging ||
                                   behavior == Behavior::GroupPagingCentered;
        descriptor.pagingDimension = behavior == Behavior::Paging ? 0
                                     : descriptor.pagingEnabled   ? solution.groupDimension()
                                                                  : 0;
        descriptor.centeringInset = solver_->centeringInset(section);
        const auto found = orthogonalOffsets_.find(section);
        descriptor.contentOffset = found == orthogonalOffsets_.end() ? ipr::Point{} : found->second;
        descriptors.push_back(descriptor);
    }
    return descriptors;
}

std::optional<ipr::Point>
CollectionViewCompositionalLayout::orthogonalScrollOffsetForSection(size_t section) const {
    if (!solver_ || section >= solver_->numberOfSections() ||
        !solver_->sectionSolution(section).isOrthogonal()) {
        return std::nullopt;
    }
    const auto found = orthogonalOffsets_.find(section);
    return found == orthogonalOffsets_.end() ? ipr::Point{} : found->second;
}

void CollectionViewCompositionalLayout::setOrthogonalScrollOffset(size_t section, ipr::Point offset) {
    // The offset is stored and the layout invalidated with the orthogonal scrolling intent.
    if (!solver_ || section >= solver_->numberOfSections() ||
        !solver_->sectionSolution(section).isOrthogonal()) {
        return;
    }
    const auto found = orthogonalOffsets_.find(section);
    if (found != orthogonalOffsets_.end() && found->second == offset) {
        return;
    }
    orthogonalOffsets_[section] = offset;
    auto context = makeInvalidationContext();
    context->intent_ = CollectionViewLayoutInvalidationIntent::OrthogonalScrolling;
    if (solver_->sectionSolution(section).section()->visibleItemsInvalidationHandler()) {
        invalidateElements(*context, updateVisibleItems(visibleRect()));
    }
    invalidateLayoutUsingContext(context);
}

ipr::Point CollectionViewCompositionalLayout::targetOrthogonalScrollOffset(
    size_t section, ipr::Point proposed, ipr::Point current
) {
    if (!solver_ || section >= solver_->numberOfSections() ||
        !solver_->sectionSolution(section).isOrthogonal()) {
        return proposed;
    }
    return solver_->validatedOrthogonalOffset(section, proposed, current);
}

} // namespace uiui
