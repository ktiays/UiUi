//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Traits/TraitCollection.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutAnchor.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutDimension.h"
#include "UiUi/Views/View/EdgeInsets.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace uiui {

class CollectionLayoutSupplementaryItem;
class CollectionLayoutDecorationItem;

// The space a layout element is solved in, NSCollectionLayoutContainer.
struct CollectionLayoutContainer {
    ipr::Size contentSize;
    DirectionalEdgeInsets contentInsets;

    // The insets actually applied: a value below 0.5 is a fraction of the container's extent, as UIKit
    // treats it.
    DirectionalEdgeInsets effectiveContentInsets() const;

    ipr::Size effectiveContentSize() const;
};

// What a section provider solves a section for, NSCollectionLayoutEnvironment: the container (the
// collection view's size less the reference insets across the scroll direction) and the traits.
struct CollectionLayoutEnvironment {
    CollectionLayoutContainer container;
    TraitCollection traitCollection;
    // The collection view's layout margins, which list sections inset their rows by (UIKit passes
    // them in the environment's private list geometry).
    DirectionalEdgeInsets layoutMargins;
    // The collection view's safe area, which its layout margins include.
    DirectionalEdgeInsets safeArea;
    // The index of the section being made; list sections space the first section apart.
    size_t sectionIndex = 0;
    // The number of sections; list sections end the last one with a larger inset.
    size_t sectionCount = 0;
    // Whether the collection view asks to leave out the top spacing of its first section
    // (_wantsCollapsedTopSpacing, from _shouldAdjustLayoutToCollapseTopSpacing): its navigation
    // controller's bar height follows its offset, as with a large title.
    bool wantsCollapsedTopSpacing = false;
};

// A leaf element of a compositional layout, NSCollectionLayoutItem: a cell with its size, content
// insets, edge spacing and attached supplementary items.
class CollectionLayoutItem {
    public:
    static std::shared_ptr<CollectionLayoutItem> make(
        CollectionLayoutSize layoutSize,
        std::vector<std::shared_ptr<CollectionLayoutSupplementaryItem>> supplementaryItems = {}
    );

    virtual ~CollectionLayoutItem() = default;

    const CollectionLayoutSize &layoutSize() const {
        return layoutSize_;
    }

    void setLayoutSize(CollectionLayoutSize size) {
        layoutSize_ = size;
    }

    // Insets of the element within its frame; ignored along estimated axes.
    const DirectionalEdgeInsets &contentInsets() const {
        return contentInsets_;
    }

    void setContentInsets(DirectionalEdgeInsets insets) {
        contentInsets_ = insets;
    }

    // Space outside the element; flexible edges share the space left in the group.
    const CollectionLayoutEdgeSpacing &edgeSpacing() const {
        return edgeSpacing_;
    }

    void setEdgeSpacing(CollectionLayoutEdgeSpacing spacing) {
        edgeSpacing_ = spacing;
    }

    const std::vector<std::shared_ptr<CollectionLayoutSupplementaryItem>> &supplementaryItems() const {
        return supplementaryItems_;
    }

    void setSupplementaryItems(std::vector<std::shared_ptr<CollectionLayoutSupplementaryItem>> items) {
        supplementaryItems_ = std::move(items);
    }

    // The content insets with the pairs along estimated axes cleared (_effectiveContentInsets).
    DirectionalEdgeInsets effectiveContentInsets() const;

    protected:
    explicit CollectionLayoutItem(CollectionLayoutSize layoutSize) : layoutSize_(layoutSize) {}

    private:
    CollectionLayoutSize layoutSize_;
    DirectionalEdgeInsets contentInsets_;
    CollectionLayoutEdgeSpacing edgeSpacing_;
    std::vector<std::shared_ptr<CollectionLayoutSupplementaryItem>> supplementaryItems_;
};

// An item a custom group places itself, NSCollectionLayoutGroupCustomItem.
struct CollectionLayoutGroupCustomItem {
    ipr::Rect frame;
    long zIndex = 0;
};

// Items arranged along an axis, NSCollectionLayoutGroup. A group without a count appends its subitems
// in turn while they fit; a group with a count places exactly that many.
class CollectionLayoutGroup : public CollectionLayoutItem {
    public:
    enum class Direction { Horizontal, Vertical, Custom };

    using CustomItemProvider =
        std::function<std::vector<CollectionLayoutGroupCustomItem>(const CollectionLayoutEnvironment &)>;

    static std::shared_ptr<CollectionLayoutGroup>
    horizontal(CollectionLayoutSize layoutSize, std::vector<std::shared_ptr<CollectionLayoutItem>> subitems);

    // Places `subitem` exactly `count` times at its own size.
    static std::shared_ptr<CollectionLayoutGroup> horizontal(
        CollectionLayoutSize layoutSize, std::shared_ptr<CollectionLayoutItem> repeatingSubitem, size_t count
    );

    static std::shared_ptr<CollectionLayoutGroup>
    vertical(CollectionLayoutSize layoutSize, std::vector<std::shared_ptr<CollectionLayoutItem>> subitems);

    static std::shared_ptr<CollectionLayoutGroup> vertical(
        CollectionLayoutSize layoutSize, std::shared_ptr<CollectionLayoutItem> repeatingSubitem, size_t count
    );

    static std::shared_ptr<CollectionLayoutGroup>
    custom(CollectionLayoutSize layoutSize, CustomItemProvider itemProvider);

    Direction direction() const {
        return direction_;
    }

    const std::vector<std::shared_ptr<CollectionLayoutItem>> &subitems() const {
        return subitems_;
    }

    // Zero for groups that fill with subitems.
    size_t count() const {
        return count_;
    }

    const std::optional<CollectionLayoutSpacing> &interItemSpacing() const {
        return interItemSpacing_;
    }

    void setInterItemSpacing(std::optional<CollectionLayoutSpacing> spacing) {
        interItemSpacing_ = spacing;
    }

    const CustomItemProvider &customItemProvider() const {
        return customItemProvider_;
    }

    private:
    CollectionLayoutGroup(CollectionLayoutSize layoutSize, Direction direction)
        : CollectionLayoutItem(layoutSize), direction_(direction) {}

    Direction direction_;
    std::vector<std::shared_ptr<CollectionLayoutItem>> subitems_;
    size_t count_ = 0;
    std::optional<CollectionLayoutSpacing> interItemSpacing_;
    CustomItemProvider customItemProvider_;
};

// A supplementary view attached to an item or group, NSCollectionLayoutSupplementaryItem. zIndex 1 by
// default.
class CollectionLayoutSupplementaryItem : public CollectionLayoutItem {
    public:
    static std::shared_ptr<CollectionLayoutSupplementaryItem> make(
        CollectionLayoutSize layoutSize,
        std::string elementKind,
        CollectionLayoutAnchor containerAnchor,
        std::optional<CollectionLayoutAnchor> itemAnchor = std::nullopt
    );

    const std::string &elementKind() const {
        return elementKind_;
    }

    const CollectionLayoutAnchor &containerAnchor() const {
        return containerAnchor_;
    }

    const std::optional<CollectionLayoutAnchor> &itemAnchor() const {
        return itemAnchor_;
    }

    long zIndex() const {
        return zIndex_;
    }

    void setZIndex(long zIndex) {
        zIndex_ = zIndex;
    }

    protected:
    CollectionLayoutSupplementaryItem(
        CollectionLayoutSize layoutSize,
        std::string elementKind,
        CollectionLayoutAnchor containerAnchor,
        std::optional<CollectionLayoutAnchor> itemAnchor
    )
        : CollectionLayoutItem(layoutSize), elementKind_(std::move(elementKind)),
          containerAnchor_(containerAnchor), itemAnchor_(itemAnchor) {}

    private:
    std::string elementKind_;
    CollectionLayoutAnchor containerAnchor_;
    std::optional<CollectionLayoutAnchor> itemAnchor_;
    long zIndex_ = 1;
};

// A header or footer of a section or of the whole layout, NSCollectionLayoutBoundarySupplementaryItem.
// By default it extends the boundary (sits outside the content) and does not pin.
class CollectionLayoutBoundarySupplementaryItem : public CollectionLayoutSupplementaryItem {
    public:
    static std::shared_ptr<CollectionLayoutBoundarySupplementaryItem> make(
        CollectionLayoutSize layoutSize,
        std::string elementKind,
        RectAlignment alignment,
        ipr::Point absoluteOffset = {}
    );

    RectAlignment alignment() const {
        return alignment_;
    }

    ipr::Point offset() const {
        return offset_;
    }

    bool extendsBoundary() const {
        return extendsBoundary_;
    }

    void setExtendsBoundary(bool extends) {
        extendsBoundary_ = extends;
    }

    bool pinToVisibleBounds() const {
        return pinToVisibleBounds_;
    }

    void setPinToVisibleBounds(bool pins) {
        pinToVisibleBounds_ = pins;
    }

    private:
    CollectionLayoutBoundarySupplementaryItem(
        CollectionLayoutSize layoutSize, std::string elementKind, RectAlignment alignment, ipr::Point offset
    );

    RectAlignment alignment_;
    ipr::Point offset_;
    bool extendsBoundary_ = true;
    bool pinToVisibleBounds_ = false;
};

// A decoration view behind a section, NSCollectionLayoutDecorationItem. Register its view class on
// the layout with registerDecorationView for the element kind.
class CollectionLayoutDecorationItem : public CollectionLayoutItem {
    public:
    static std::shared_ptr<CollectionLayoutDecorationItem> background(std::string elementKind);

    const std::string &elementKind() const {
        return elementKind_;
    }

    long zIndex() const {
        return zIndex_;
    }

    void setZIndex(long zIndex) {
        zIndex_ = zIndex;
    }

    private:
    explicit CollectionLayoutDecorationItem(std::string elementKind);

    std::string elementKind_;
    long zIndex_ = 0;
};

} // namespace uiui
