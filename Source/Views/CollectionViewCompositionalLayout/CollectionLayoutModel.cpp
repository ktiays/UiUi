//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutItem.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutSection.h"
#include <algorithm>
#include <stdexcept>

namespace uiui {

// MARK: - Anchor

ipr::Point CollectionLayoutAnchor::anchorPoint() const {
    // The unit point the edges select, centered on unselected axes.
    const bool leading = contains(edges_, DirectionalRectEdge::Leading);
    const bool trailing = contains(edges_, DirectionalRectEdge::Trailing);
    const bool top = contains(edges_, DirectionalRectEdge::Top);
    const bool bottom = contains(edges_, DirectionalRectEdge::Bottom);
    return {
        leading && !trailing   ? 0.0
        : trailing && !leading ? 1.0
                               : 0.5,
        top && !bottom   ? 0.0
        : bottom && !top ? 1.0
                         : 0.5,
    };
}

ipr::Rect CollectionLayoutAnchor::itemFrame(
    ipr::Rect containerRect, ipr::Size itemSize, const std::optional<CollectionLayoutAnchor> &itemAnchor
) const {
    // The item's own anchor point sits on the container's; fractional offsets are in item-size units.
    const auto containerPoint = anchorPoint();
    const ipr::Point point{
        containerRect.origin.x + containerPoint.x * containerRect.size.width,
        containerRect.origin.y + containerPoint.y * containerRect.size.height,
    };
    const auto own = (itemAnchor ? *itemAnchor : *this).anchorPoint();
    ipr::Rect frame{
        point.x - own.x * itemSize.width, point.y - own.y * itemSize.height, itemSize.width, itemSize.height
    };
    const auto applyOffset = [&](const CollectionLayoutAnchor &anchor) {
        auto offset = anchor.offset();
        if (anchor.isFractionalOffset()) {
            offset = {offset.x * itemSize.width, offset.y * itemSize.height};
        }
        frame.origin.x += offset.x;
        frame.origin.y += offset.y;
    };
    applyOffset(*this);
    if (itemAnchor && itemAnchor->offset() != ipr::Point{}) {
        applyOffset(*itemAnchor);
    }
    return frame;
}

// MARK: - Container

DirectionalEdgeInsets CollectionLayoutContainer::effectiveContentInsets() const {
    // Values below 0.5 are fractions of the container.
    const auto effective = [](double value, double extent) {
        return value != 0 && value < 0.5 ? value * extent : value;
    };
    return {
        effective(contentInsets.top, contentSize.height),
        effective(contentInsets.leading, contentSize.width),
        effective(contentInsets.bottom, contentSize.height),
        effective(contentInsets.trailing, contentSize.width),
    };
}

ipr::Size CollectionLayoutContainer::effectiveContentSize() const {
    const auto insets = effectiveContentInsets();
    return {
        std::max(0.0, contentSize.width - insets.leading - insets.trailing),
        std::max(0.0, contentSize.height - insets.top - insets.bottom),
    };
}

// MARK: - Items

std::shared_ptr<CollectionLayoutItem> CollectionLayoutItem::make(
    CollectionLayoutSize layoutSize,
    std::vector<std::shared_ptr<CollectionLayoutSupplementaryItem>> supplementaryItems
) {
    auto item = std::shared_ptr<CollectionLayoutItem>(new CollectionLayoutItem(layoutSize));
    item->setSupplementaryItems(std::move(supplementaryItems));
    return item;
}

DirectionalEdgeInsets CollectionLayoutItem::effectiveContentInsets() const {
    auto insets = contentInsets_;
    if (layoutSize_.widthDimension.isEstimated()) {
        insets.leading = 0;
        insets.trailing = 0;
    }
    if (layoutSize_.heightDimension.isEstimated()) {
        insets.top = 0;
        insets.bottom = 0;
    }
    return insets;
}

std::shared_ptr<CollectionLayoutGroup> CollectionLayoutGroup::horizontal(
    CollectionLayoutSize layoutSize, std::vector<std::shared_ptr<CollectionLayoutItem>> subitems
) {
    if (subitems.empty()) {
        throw std::invalid_argument("CollectionLayoutGroup requires at least one subitem");
    }
    auto group =
        std::shared_ptr<CollectionLayoutGroup>(new CollectionLayoutGroup(layoutSize, Direction::Horizontal));
    group->subitems_ = std::move(subitems);
    return group;
}

std::shared_ptr<CollectionLayoutGroup> CollectionLayoutGroup::horizontal(
    CollectionLayoutSize layoutSize, std::shared_ptr<CollectionLayoutItem> repeatingSubitem, size_t count
) {
    auto group = horizontal(
        layoutSize, std::vector<std::shared_ptr<CollectionLayoutItem>>{std::move(repeatingSubitem)}
    );
    group->count_ = count;
    return group;
}

std::shared_ptr<CollectionLayoutGroup> CollectionLayoutGroup::vertical(
    CollectionLayoutSize layoutSize, std::vector<std::shared_ptr<CollectionLayoutItem>> subitems
) {
    if (subitems.empty()) {
        throw std::invalid_argument("CollectionLayoutGroup requires at least one subitem");
    }
    auto group =
        std::shared_ptr<CollectionLayoutGroup>(new CollectionLayoutGroup(layoutSize, Direction::Vertical));
    group->subitems_ = std::move(subitems);
    return group;
}

std::shared_ptr<CollectionLayoutGroup> CollectionLayoutGroup::vertical(
    CollectionLayoutSize layoutSize, std::shared_ptr<CollectionLayoutItem> repeatingSubitem, size_t count
) {
    auto group =
        vertical(layoutSize, std::vector<std::shared_ptr<CollectionLayoutItem>>{std::move(repeatingSubitem)});
    group->count_ = count;
    return group;
}

std::shared_ptr<CollectionLayoutGroup>
CollectionLayoutGroup::custom(CollectionLayoutSize layoutSize, CustomItemProvider itemProvider) {
    if (!itemProvider) {
        throw std::invalid_argument("CollectionLayoutGroup requires an item provider");
    }
    auto group =
        std::shared_ptr<CollectionLayoutGroup>(new CollectionLayoutGroup(layoutSize, Direction::Custom));
    group->customItemProvider_ = std::move(itemProvider);
    return group;
}

std::shared_ptr<CollectionLayoutSupplementaryItem> CollectionLayoutSupplementaryItem::make(
    CollectionLayoutSize layoutSize,
    std::string elementKind,
    CollectionLayoutAnchor containerAnchor,
    std::optional<CollectionLayoutAnchor> itemAnchor
) {
    if (elementKind.empty()) {
        throw std::invalid_argument("CollectionLayoutSupplementaryItem requires an element kind");
    }
    return std::shared_ptr<CollectionLayoutSupplementaryItem>(
        new CollectionLayoutSupplementaryItem(layoutSize, std::move(elementKind), containerAnchor, itemAnchor)
    );
}

CollectionLayoutBoundarySupplementaryItem::CollectionLayoutBoundarySupplementaryItem(
    CollectionLayoutSize layoutSize, std::string elementKind, RectAlignment alignment, ipr::Point offset
)
    : CollectionLayoutSupplementaryItem(
          layoutSize,
          std::move(elementKind),
          CollectionLayoutAnchor::withEdges(DirectionalRectEdge::None),
          std::nullopt
      ),
      alignment_(alignment), offset_(offset) {}

std::shared_ptr<CollectionLayoutBoundarySupplementaryItem> CollectionLayoutBoundarySupplementaryItem::make(
    CollectionLayoutSize layoutSize,
    std::string elementKind,
    RectAlignment alignment,
    ipr::Point absoluteOffset
) {
    if (elementKind.empty()) {
        throw std::invalid_argument("CollectionLayoutBoundarySupplementaryItem requires an element kind");
    }
    return std::shared_ptr<CollectionLayoutBoundarySupplementaryItem>(
        new CollectionLayoutBoundarySupplementaryItem(
            layoutSize, std::move(elementKind), alignment, absoluteOffset
        )
    );
}

CollectionLayoutDecorationItem::CollectionLayoutDecorationItem(std::string elementKind)
    : CollectionLayoutItem(
          {CollectionLayoutDimension::fractionalWidth(1), CollectionLayoutDimension::fractionalHeight(1)}
      ),
      elementKind_(std::move(elementKind)) {}

std::shared_ptr<CollectionLayoutDecorationItem>
CollectionLayoutDecorationItem::background(std::string elementKind) {
    if (elementKind.empty()) {
        throw std::invalid_argument("CollectionLayoutDecorationItem requires an element kind");
    }
    return std::shared_ptr<CollectionLayoutDecorationItem>(
        new CollectionLayoutDecorationItem(std::move(elementKind))
    );
}

std::shared_ptr<CollectionLayoutSection>
CollectionLayoutSection::make(std::shared_ptr<CollectionLayoutGroup> group) {
    if (!group) {
        throw std::invalid_argument("CollectionLayoutSection requires a group");
    }
    return std::shared_ptr<CollectionLayoutSection>(new CollectionLayoutSection(std::move(group)));
}

void CollectionLayoutSection::enrichLayoutAttributes(
    CollectionViewLayoutAttributes &, size_t, const CollectionLayoutInteractionState &
) const {}

} // namespace uiui
