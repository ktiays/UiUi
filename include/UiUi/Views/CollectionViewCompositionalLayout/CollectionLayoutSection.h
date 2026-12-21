//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/CollectionView/CollectionViewLayoutAttributes.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutItem.h"
#include "UiUi/Views/CollectionViewList/CollectionLayoutListConfiguration.h"
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace uiui {

// UIContentInsetsReference: which insets a section's content and headers are laid out within. Only
// the edges across the scroll direction take them.
enum class ContentInsetsReference { Automatic, None, SafeArea, LayoutMargins, ReadableContent };

// UICollectionLayoutSectionOrthogonalScrollingBehavior.
enum class CollectionLayoutSectionOrthogonalScrollingBehavior {
    None,
    Continuous,
    ContinuousGroupLeadingBoundary,
    Paging,
    GroupPaging,
    GroupPagingCentered,
};

// UICollectionLayoutSectionOrthogonalScrollingProperties.
struct CollectionLayoutSectionOrthogonalScrollingProperties {
    enum class Bounce { Automatic, Always, Never };

    // A negative rate selects ScrollView::DecelerationRateNormal.
    double decelerationRate = -1;
    Bounce bounce = Bounce::Automatic;
};

// A displayed item passed to a section's visibleItemsInvalidationHandler, NSCollectionLayoutVisibleItem.
// Changing its geometry or appearance changes the displayed element until the next change.
class CollectionLayoutVisibleItem {
    public:
    explicit CollectionLayoutVisibleItem(std::shared_ptr<CollectionViewLayoutAttributes> attributes)
        : attributes_(std::move(attributes)) {}

    ipr::Rect frame() const {
        return attributes_->frame();
    }

    ipr::Point center() const {
        return attributes_->center();
    }

    void setCenter(ipr::Point center) {
        attributes_->setCenter(center);
        dirty_ = true;
    }

    double alpha() const {
        return attributes_->alpha();
    }

    void setAlpha(double alpha) {
        attributes_->setAlpha(alpha);
        dirty_ = true;
    }

    long zIndex() const {
        return attributes_->zIndex();
    }

    void setZIndex(long zIndex) {
        attributes_->setZIndex(zIndex);
        dirty_ = true;
    }

    const ipr::Transform3D &transform3D() const {
        return attributes_->transform3D();
    }

    void setTransform3D(const ipr::Transform3D &transform) {
        attributes_->setTransform3D(transform);
        dirty_ = true;
    }

    bool isHidden() const {
        return attributes_->isHidden();
    }

    void setHidden(bool hidden) {
        attributes_->setHidden(hidden);
        dirty_ = true;
    }

    const IndexPath &indexPath() const {
        return attributes_->indexPath();
    }

    CollectionElementCategory representedElementCategory() const {
        return attributes_->representedElementCategory();
    }

    const std::string &representedElementKind() const {
        return attributes_->representedElementKind();
    }

    bool isDirty() const {
        return dirty_;
    }

    const std::shared_ptr<CollectionViewLayoutAttributes> &attributes() const {
        return attributes_;
    }

    private:
    std::shared_ptr<CollectionViewLayoutAttributes> attributes_;
    bool dirty_ = false;
};

// A decoration attached to one edge of every item of a section, as the list section's separator
// decorations: as wide as the item, `thickness` tall, at the item's top or bottom edge.
struct CollectionLayoutItemDecoration {
    std::string elementKind;
    bool bottom = true;
    double thickness = 1;
    long zIndex = 0;
};

// What a section's attributes depend on besides geometry, as the interaction state passed to
// _enrichLayoutAttributes:interactionState:: whether an item shows a highlighted or selected fill, and the
// separator insets the item's cell prefers (_sectionPreferredBottomSeparatorInsetsForIndexPath:).
struct CollectionLayoutInteractionState {
    std::function<bool(const IndexPath &)> hasBackgroundFill;
    std::function<std::optional<DirectionalEdgeInsets>(const IndexPath &)> preferredSeparatorInsets;
};

// A section of a compositional layout, NSCollectionLayoutSection: a group repeated along the scroll
// direction (or across it, when the section scrolls orthogonally), with insets, boundary
// supplementary items and background decorations.
class CollectionLayoutSection {
    public:
    using VisibleItemsInvalidationHandler = std::function<void(
        std::vector<CollectionLayoutVisibleItem> &,
        ipr::Point contentOffset,
        const CollectionLayoutEnvironment &
    )>;

    static std::shared_ptr<CollectionLayoutSection> make(std::shared_ptr<CollectionLayoutGroup> group);

    // A section of list rows, as sectionWithListConfiguration:layoutEnvironment:.
    static std::shared_ptr<CollectionLayoutSection> list(
        const CollectionLayoutListConfiguration &configuration, const CollectionLayoutEnvironment &environment
    );

    virtual ~CollectionLayoutSection() = default;

    // Whether the section depends on its collection view's layout adjustments, so a change of them
    // invalidates the layout (_shouldInvalidateForScrollViewLayoutAdjustmentsChange). List sections do.
    virtual bool shouldInvalidateForScrollViewLayoutAdjustmentsChange() const {
        return false;
    }

    // Adds the section's own information to an element's computed attributes, as
    // _enrichLayoutAttributes:interactionState:. List sections set corners, separators and z order.
    virtual void enrichLayoutAttributes(
        CollectionViewLayoutAttributes &attributes,
        size_t itemCount,
        const CollectionLayoutInteractionState &state
    ) const;

    // The decorations attached to each item, queried and invalidated with the item's index path.
    const std::vector<CollectionLayoutItemDecoration> &itemDecorations() const {
        return itemDecorations_;
    }

    const std::shared_ptr<CollectionLayoutGroup> &group() const {
        return group_;
    }

    const DirectionalEdgeInsets &contentInsets() const {
        return contentInsets_;
    }

    void setContentInsets(DirectionalEdgeInsets insets) {
        contentInsets_ = insets;
    }

    // Automatic uses the layout configuration's reference.
    ContentInsetsReference contentInsetsReference() const {
        return contentInsetsReference_;
    }

    void setContentInsetsReference(ContentInsetsReference reference) {
        contentInsetsReference_ = reference;
    }

    ContentInsetsReference supplementaryContentInsetsReference() const {
        return supplementaryContentInsetsReference_;
    }

    void setSupplementaryContentInsetsReference(ContentInsetsReference reference) {
        supplementaryContentInsetsReference_ = reference;
    }

    // Whether boundary supplementary items take the section's content insets across the scroll
    // direction.
    bool supplementariesFollowContentInsets() const {
        return supplementariesFollowContentInsets_;
    }

    void setSupplementariesFollowContentInsets(bool follows) {
        supplementariesFollowContentInsets_ = follows;
    }

    double interGroupSpacing() const {
        return interGroupSpacing_;
    }

    void setInterGroupSpacing(double spacing) {
        interGroupSpacing_ = spacing;
    }

    CollectionLayoutSectionOrthogonalScrollingBehavior orthogonalScrollingBehavior() const {
        return orthogonalScrollingBehavior_;
    }

    void setOrthogonalScrollingBehavior(CollectionLayoutSectionOrthogonalScrollingBehavior behavior) {
        orthogonalScrollingBehavior_ = behavior;
    }

    const CollectionLayoutSectionOrthogonalScrollingProperties &orthogonalScrollingProperties() const {
        return orthogonalScrollingProperties_;
    }

    void setOrthogonalScrollingProperties(CollectionLayoutSectionOrthogonalScrollingProperties properties) {
        orthogonalScrollingProperties_ = properties;
    }

    const std::vector<std::shared_ptr<CollectionLayoutBoundarySupplementaryItem>> &
    boundarySupplementaryItems() const {
        return boundarySupplementaryItems_;
    }

    void setBoundarySupplementaryItems(
        std::vector<std::shared_ptr<CollectionLayoutBoundarySupplementaryItem>> items
    ) {
        boundarySupplementaryItems_ = std::move(items);
    }

    const std::vector<std::shared_ptr<CollectionLayoutDecorationItem>> &decorationItems() const {
        return decorationItems_;
    }

    void setDecorationItems(std::vector<std::shared_ptr<CollectionLayoutDecorationItem>> items) {
        decorationItems_ = std::move(items);
    }

    // Called with the displayed items whenever the section's visible region changes.
    const VisibleItemsInvalidationHandler &visibleItemsInvalidationHandler() const {
        return visibleItemsInvalidationHandler_;
    }

    void setVisibleItemsInvalidationHandler(VisibleItemsInvalidationHandler handler) {
        visibleItemsInvalidationHandler_ = std::move(handler);
    }

    bool scrollsOrthogonally() const {
        return orthogonalScrollingBehavior_ != CollectionLayoutSectionOrthogonalScrollingBehavior::None;
    }

    protected:
    explicit CollectionLayoutSection(std::shared_ptr<CollectionLayoutGroup> group)
        : group_(std::move(group)) {}

    void setItemDecorations(std::vector<CollectionLayoutItemDecoration> decorations) {
        itemDecorations_ = std::move(decorations);
    }

    private:
    std::shared_ptr<CollectionLayoutGroup> group_;
    DirectionalEdgeInsets contentInsets_;
    ContentInsetsReference contentInsetsReference_ = ContentInsetsReference::Automatic;
    ContentInsetsReference supplementaryContentInsetsReference_ = ContentInsetsReference::Automatic;
    bool supplementariesFollowContentInsets_ = true;
    double interGroupSpacing_ = 0;
    CollectionLayoutSectionOrthogonalScrollingBehavior orthogonalScrollingBehavior_ =
        CollectionLayoutSectionOrthogonalScrollingBehavior::None;
    CollectionLayoutSectionOrthogonalScrollingProperties orthogonalScrollingProperties_;
    std::vector<std::shared_ptr<CollectionLayoutBoundarySupplementaryItem>> boundarySupplementaryItems_;
    std::vector<std::shared_ptr<CollectionLayoutDecorationItem>> decorationItems_;
    std::vector<CollectionLayoutItemDecoration> itemDecorations_;
    VisibleItemsInvalidationHandler visibleItemsInvalidationHandler_;
};

} // namespace uiui
