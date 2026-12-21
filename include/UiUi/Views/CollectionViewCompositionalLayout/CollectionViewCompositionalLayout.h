//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionView.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutSection.h"
#include <functional>
#include <map>
#include <memory>
#include <optional>

namespace uiui {

namespace detail::compositionalLayout {
class CompositionalLayoutSolver;
struct SolvedElement;
} // namespace detail::compositionalLayout

// UICollectionViewCompositionalLayoutConfiguration.
struct CollectionViewCompositionalLayoutConfiguration {
    CollectionViewScrollDirection scrollDirection = CollectionViewScrollDirection::Vertical;
    double interSectionSpacing = 0;
    // Headers and footers of the whole layout; their index paths have the item IndexPath::NotFound.
    std::vector<std::shared_ptr<CollectionLayoutBoundarySupplementaryItem>> boundarySupplementaryItems;
    ContentInsetsReference contentInsetsReference = ContentInsetsReference::SafeArea;
};

// A layout composed of sections, groups and items, UICollectionViewCompositionalLayout. Each section is
// one group solved once and repeated for the section's items; sections stack along the scroll
// direction. Sections can scroll across the scroll direction in nested scroll views.
//
// Estimated dimensions are measured with the views' sizeThatFits (UIKit measures with Auto Layout);
// list configurations are not provided. See CollectionView.md.
class CollectionViewCompositionalLayout : public CollectionViewLayout {
    public:
    using SectionProvider = std::function<
        std::shared_ptr<CollectionLayoutSection>(size_t section, const CollectionLayoutEnvironment &)>;

    explicit CollectionViewCompositionalLayout(
        std::shared_ptr<CollectionLayoutSection> section,
        CollectionViewCompositionalLayoutConfiguration configuration = {}
    );

    explicit CollectionViewCompositionalLayout(
        SectionProvider sectionProvider, CollectionViewCompositionalLayoutConfiguration configuration = {}
    );

    ~CollectionViewCompositionalLayout() override;

    // A layout whose every section is a list section with the configuration, as
    // UICollectionViewCompositionalLayout.list(using:).
    static std::shared_ptr<CollectionViewCompositionalLayout>
    list(CollectionLayoutListConfiguration configuration);

    std::optional<Color> defaultBackgroundColor() const override;

    const CollectionViewCompositionalLayoutConfiguration &configuration() const {
        return configuration_;
    }

    void setConfiguration(CollectionViewCompositionalLayoutConfiguration configuration);

    // MARK: CollectionViewLayout

    void prepareLayout() override;

    ipr::Size collectionViewContentSize() override;

    std::vector<std::shared_ptr<CollectionViewLayoutAttributes>>
    layoutAttributesForElementsInRect(ipr::Rect rect) override;

    std::shared_ptr<CollectionViewLayoutAttributes>
    layoutAttributesForItemAtIndexPath(const IndexPath &indexPath) override;

    std::shared_ptr<CollectionViewLayoutAttributes> layoutAttributesForSupplementaryViewOfKind(
        const std::string &elementKind, const IndexPath &indexPath
    ) override;

    std::shared_ptr<CollectionViewLayoutAttributes> layoutAttributesForDecorationViewOfKind(
        const std::string &elementKind, const IndexPath &indexPath
    ) override;

    void invalidateLayoutWithContext(
        const std::shared_ptr<CollectionViewLayoutInvalidationContext> &context
    ) override;

    bool shouldInvalidateLayoutForBoundsChange(ipr::Rect newBounds) override;

    std::shared_ptr<CollectionViewLayoutInvalidationContext>
    invalidationContextForBoundsChange(ipr::Rect newBounds) override;

    bool shouldInvalidateLayoutForPreferredLayoutAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
        const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
    ) override;

    std::shared_ptr<CollectionViewLayoutInvalidationContext> invalidationContextForPreferredLayoutAttributes(
        const std::shared_ptr<CollectionViewLayoutAttributes> &preferredAttributes,
        const std::shared_ptr<CollectionViewLayoutAttributes> &originalAttributes
    ) override;

    void prepareForCollectionViewUpdates(const std::vector<CollectionViewUpdateItem> &updateItems) override;

    std::shared_ptr<CollectionViewLayoutAttributes>
    initialLayoutAttributesForAppearingItemAtIndexPath(const IndexPath &indexPath) override;

    CollectionViewLayoutAxis layoutAxis() const override;

    // Left to right for applications linked on iOS 14 or later, which solve the layout left to right and
    // mirror it with the collection view.
    UserInterfaceLayoutDirection developmentLayoutDirection() const override;

    bool estimatesSizes() const override;

    bool constrainsWidthForSelfSizing(const CollectionViewLayoutAttributes &attributes) const override;

    bool constrainsHeightForSelfSizing(const CollectionViewLayoutAttributes &attributes) const override;

    bool supplementaryElementKindFollowsItems(const std::string &elementKind) const override;

    private:
    friend class CollectionView;

    const CollectionLayoutListConfiguration *listConfigurationForSection(size_t index) const;

    bool hasSwipeActions() const {
        return hasSwipeActions_;
    }

    // The views of the list sections' background and separator decorations.
    void registerListDecorationViews();

    void cellBackgroundChangedAtIndexPath(const IndexPath &indexPath) override;

    void scrollViewLayoutAdjustmentsChanged() override;

    void setCollectionView(const std::shared_ptr<CollectionView> &collectionView) override;

    // Gives the collection view its default bounces for the scroll direction.
    void updateCollectionViewForScrollDirection();

    // Adds the item decorations of the items, such as list separators, to the context.
    void invalidateItemDecorations(
        CollectionViewLayoutInvalidationContext &context, const std::vector<IndexPath> &indexPaths
    ) const;

    bool hasOrthogonalScrollingSections() const override;

    std::vector<detail::OrthogonalSectionDescriptor> orthogonalSectionDescriptors() const override;

    std::optional<ipr::Point> orthogonalScrollOffsetForSection(size_t section) const override;

    void setOrthogonalScrollOffset(size_t section, ipr::Point offset) override;

    ipr::Point targetOrthogonalScrollOffset(size_t section, ipr::Point proposed, ipr::Point current) override;

    struct ElementKey {
        CollectionElementCategory category = CollectionElementCategory::Cell;
        std::string kind;
        IndexPath indexPath;

        auto operator<=>(const ElementKey &) const = default;
    };

    // _fullResolve: asks the section provider for every section and solves the layout for the collection
    // view's current size.
    void fullResolve();

    void resolveIfNeeded();

    std::shared_ptr<CollectionLayoutSection>
    sectionAtIndex(size_t section, const CollectionLayoutEnvironment &environment) const;

    ipr::Rect visibleRect() const;

    std::shared_ptr<CollectionViewLayoutAttributes>
    makeAttributes(const detail::compositionalLayout::SolvedElement &element) const;

    // Runs the sections' visible items handlers for the visible rect and returns the elements whose
    // mutated attributes changed.
    std::vector<ElementKey> updateVisibleItems(ipr::Rect visibleBounds);

    bool hasVisibleItemsHandlers() const;

    // Adds the elements to the context's targeted invalidations.
    static void invalidateElements(
        CollectionViewLayoutInvalidationContext &context, const std::vector<ElementKey> &elements
    );

    // Moves measured sizes with their items across a batch update.
    void shiftPreferredSizes(const std::vector<CollectionViewUpdateItem> &updateItems);

    CollectionViewCompositionalLayoutConfiguration configuration_;
    std::shared_ptr<CollectionLayoutSection> sectionTemplate_;
    SectionProvider sectionProvider_;
    std::unique_ptr<detail::compositionalLayout::CompositionalLayoutSolver> solver_;
    // The solution before the running batch update, for the pre-update frames of moving items.
    std::unique_ptr<detail::compositionalLayout::CompositionalLayoutSolver> previousSolver_;
    // Scroll offsets of orthogonal sections relative to their resting positions.
    std::map<size_t, ipr::Point> orthogonalOffsets_;
    std::map<IndexPath, ipr::Size> preferredItemSizes_;
    // The separator insets list cells prefer (_sectionPreferredBottomSeparatorInsetsForIndexPath:).
    std::map<IndexPath, DirectionalEdgeInsets> preferredSeparatorInsets_;
    std::map<std::pair<std::string, IndexPath>, ipr::Size> preferredSupplementarySizes_;
    // Attributes the visible items handlers changed, applied over the solved ones.
    std::map<ElementKey, std::shared_ptr<CollectionViewLayoutAttributes>> mutatedAttributes_;
    ipr::Rect solvedBounds_;
    // _layoutRTL: set once the collection view resolves right to left, and kept.
    bool layoutRTL_ = false;
    bool needsFullResolve_ = true;
    std::optional<Color> listBackgroundColor_;
    bool hasSwipeActions_ = false;
};

} // namespace uiui
