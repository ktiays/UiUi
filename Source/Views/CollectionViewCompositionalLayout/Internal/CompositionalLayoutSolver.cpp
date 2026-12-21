//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewCompositionalLayout/Internal/CompositionalLayoutSolver.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui::detail::compositionalLayout {
namespace {

namespace geometry = collectionView::geometry;

constexpr double epsilon = std::numeric_limits<double>::epsilon();
constexpr size_t unlimitedFrameCount = std::numeric_limits<size_t>::max() / 4;

double minimum(const ipr::Rect &rect, Axis axis) {
    return axis == Axis::Horizontal ? rect.origin.x : rect.origin.y;
}

double maximum(const ipr::Rect &rect, Axis axis) {
    return axis == Axis::Horizontal ? rect.origin.x + rect.size.width : rect.origin.y + rect.size.height;
}

ipr::Rect offsetRect(const ipr::Rect &rect, ipr::Point by) {
    return {rect.origin.x + by.x, rect.origin.y + by.y, rect.size.width, rect.size.height};
}

ipr::Point along(Axis axis, double value) {
    ipr::Point point;
    component(point, axis) = value;
    return point;
}

ipr::Point operator+(ipr::Point a, ipr::Point b) {
    return {a.x + b.x, a.y + b.y};
}

// The leading (or top) and trailing (or bottom) insets along an axis.
std::pair<double, double> insetsAlong(const DirectionalEdgeInsets &insets, Axis axis) {
    return axis == Axis::Horizontal ? std::pair{insets.leading, insets.trailing}
                                    : std::pair{insets.top, insets.bottom};
}

// Insets on the edges across `axis` only.
DirectionalEdgeInsets insetsAcross(const DirectionalEdgeInsets &insets, Axis axis) {
    return axis == Axis::Vertical ? DirectionalEdgeInsets{0, insets.leading, 0, insets.trailing}
                                  : DirectionalEdgeInsets{insets.top, 0, insets.bottom, 0};
}

ipr::Size shrink(ipr::Size size, const DirectionalEdgeInsets &insets) {
    return {
        std::max(0.0, size.width - insets.leading - insets.trailing),
        std::max(0.0, size.height - insets.top - insets.bottom)
    };
}

bool isContainerSize(const CollectionLayoutSize &size) {
    return size.widthDimension == CollectionLayoutDimension::fractionalWidth(1) &&
           size.heightDimension == CollectionLayoutDimension::fractionalHeight(1);
}

// A partial group ends after its last item.
double partialExtent(const ItemSolution &solution, size_t itemCount, Axis axis) {
    std::optional<ipr::Rect> all;
    std::optional<ipr::Rect> used;
    for (const auto &frame : solution.frames) {
        if (frame.kind != FrameResult::Kind::Item) {
            continue;
        }
        all = all ? geometry::unionRect(*all, frame.frame) : frame.frame;
        if (frame.index < itemCount) {
            used = used ? geometry::unionRect(*used, frame.frame) : frame.frame;
        }
    }
    const double extent = component(solution.layoutSize, axis);
    if (!all || !used) {
        return extent;
    }
    return extent + (maximum(*used, axis) - maximum(*all, axis));
}

void collectItemSupplementaryKinds(const CollectionLayoutItem &item, std::vector<std::string> &kinds) {
    for (const auto &supplementary : item.supplementaryItems()) {
        if (std::find(kinds.begin(), kinds.end(), supplementary->elementKind()) == kinds.end()) {
            kinds.push_back(supplementary->elementKind());
        }
    }
    if (const auto *group = dynamic_cast<const CollectionLayoutGroup *>(&item)) {
        for (const auto &subitem : group->subitems()) {
            collectItemSupplementaryKinds(*subitem, kinds);
        }
    }
}

Axis dependentAxes(const CollectionLayoutItem &item) {
    Axis axes = containerSizeDependentAxes(item.layoutSize());
    for (const auto &supplementary : item.supplementaryItems()) {
        axes |= containerSizeDependentAxes(supplementary->layoutSize());
    }
    if (const auto *group = dynamic_cast<const CollectionLayoutGroup *>(&item)) {
        for (const auto &subitem : group->subitems()) {
            axes |= dependentAxes(*subitem);
        }
    }
    return axes;
}

bool pinsToTop(RectAlignment alignment) {
    return alignment == RectAlignment::None || alignment == RectAlignment::Top ||
           alignment == RectAlignment::TopLeading || alignment == RectAlignment::TopTrailing;
}

bool pinsToBottom(RectAlignment alignment) {
    return alignment == RectAlignment::None || alignment == RectAlignment::Bottom ||
           alignment == RectAlignment::BottomLeading || alignment == RectAlignment::BottomTrailing;
}

bool pinsToLeading(RectAlignment alignment) {
    return alignment == RectAlignment::None || alignment == RectAlignment::Leading ||
           alignment == RectAlignment::TopLeading || alignment == RectAlignment::BottomLeading;
}

bool pinsToTrailing(RectAlignment alignment) {
    return alignment == RectAlignment::None || alignment == RectAlignment::Trailing ||
           alignment == RectAlignment::TopTrailing || alignment == RectAlignment::BottomTrailing;
}

} // namespace

// MARK: - Content insets environment

DirectionalEdgeInsets
ContentInsetsEnvironment::effectiveInsets(ContentInsetsReference reference, Axis layoutAxis) const {
    if (reference == ContentInsetsReference::Automatic) {
        reference = this->reference == ContentInsetsReference::Automatic ? ContentInsetsReference::None
                                                                         : this->reference;
    }
    DirectionalEdgeInsets insets;
    switch (reference) {
        case ContentInsetsReference::SafeArea:
            insets = safeArea;
            break;
        case ContentInsetsReference::LayoutMargins:
            insets = layoutMargins;
            break;
        case ContentInsetsReference::ReadableContent:
            insets = readableContent;
            break;
        default:
            break;
    }
    return insetsAcross(insets, layoutAxis);
}

// MARK: - Auxiliary items

void AuxiliaryItemSolver::solve(
    const std::vector<std::shared_ptr<CollectionLayoutBoundarySupplementaryItem>> &items,
    const CollectionLayoutContainer &hostContainer,
    ipr::Size hostContentSize,
    Axis layoutAxis,
    double displayScale,
    const PreferredSize &preferredSize
) {
    frames_.clear();
    hostContentOffset_ = {};
    const Axis crossAxis = orthogonal(layoutAxis);
    ipr::Rect primary{0, 0, hostContentSize.width, hostContentSize.height};
    if (primary.size.width * primary.size.height == 0) {
        component(primary.size, crossAxis) = component(hostContainer.contentSize, crossAxis);
    }
    contentSize_ = primary.size;
    if (items.empty()) {
        return;
    }
    // The items are inset like the host's content across the scroll axis, never along it.
    const auto hostInsets = insetsAcross(hostContainer.effectiveContentInsets(), layoutAxis);
    const ipr::Rect anchorRect{
        primary.origin.x + hostInsets.leading,
        primary.origin.y + hostInsets.top,
        std::max(0.0, primary.size.width - hostInsets.leading - hostInsets.trailing),
        std::max(0.0, primary.size.height - hostInsets.top - hostInsets.bottom),
    };
    ipr::Rect extended = primary;
    std::map<std::string, size_t> kindCounts;
    for (const auto &item : items) {
        // Boundary alignment to anchors: the primary edge lies along the scroll axis.
        const auto alignment = item->alignment();
        DirectionalRectEdge top = DirectionalRectEdge::None;
        DirectionalRectEdge leading = DirectionalRectEdge::None;
        switch (alignment) {
            case RectAlignment::Top:
                top = DirectionalRectEdge::Top;
                break;
            case RectAlignment::TopLeading:
                top = DirectionalRectEdge::Top;
                leading = DirectionalRectEdge::Leading;
                break;
            case RectAlignment::Leading:
                leading = DirectionalRectEdge::Leading;
                break;
            case RectAlignment::BottomLeading:
                top = DirectionalRectEdge::Bottom;
                leading = DirectionalRectEdge::Leading;
                break;
            case RectAlignment::Bottom:
                top = DirectionalRectEdge::Bottom;
                break;
            case RectAlignment::BottomTrailing:
                top = DirectionalRectEdge::Bottom;
                leading = DirectionalRectEdge::Trailing;
                break;
            case RectAlignment::Trailing:
                leading = DirectionalRectEdge::Trailing;
                break;
            case RectAlignment::TopTrailing:
                top = DirectionalRectEdge::Top;
                leading = DirectionalRectEdge::Trailing;
                break;
            case RectAlignment::None:
                break;
        }
        const auto primaryEdge = layoutAxis == Axis::Vertical ? top : leading;
        const auto secondaryEdge = layoutAxis == Axis::Vertical ? leading : top;
        const auto containerAnchor =
            CollectionLayoutAnchor::withEdges(primaryEdge | secondaryEdge, item->offset());
        std::optional<CollectionLayoutAnchor> itemAnchor;
        if (item->extendsBoundary() && primaryEdge != DirectionalRectEdge::None) {
            const auto opposite = primaryEdge == DirectionalRectEdge::Top      ? DirectionalRectEdge::Bottom
                                  : primaryEdge == DirectionalRectEdge::Bottom ? DirectionalRectEdge::Top
                                  : primaryEdge == DirectionalRectEdge::Leading
                                      ? DirectionalRectEdge::Trailing
                                      : DirectionalRectEdge::Leading;
            itemAnchor = CollectionLayoutAnchor::withEdges(opposite | secondaryEdge);
        }
        const size_t index = kindCounts[item->elementKind()]++;
        const auto &layoutSize = item->layoutSize();
        auto size = effectiveSize(layoutSize, hostContainer, displayScale);
        const auto insets = item->effectiveContentInsets();
        if (preferredSize) {
            // A self-sized view reports its own frame; the item's space adds the content insets.
            if (const auto preferred = preferredSize(item->elementKind(), index)) {
                if (layoutSize.widthDimension.isEstimated()) {
                    size.width = preferred->width + insets.leading + insets.trailing;
                }
                if (layoutSize.heightDimension.isEstimated()) {
                    size.height = preferred->height + insets.top + insets.bottom;
                }
            }
        }
        // The item reserves its whole space; its view takes the space less the content insets.
        const auto space = containerAnchor.itemFrame(anchorRect, size, itemAnchor);
        const auto frame = geometry::inset(space, insets.top, insets.leading, insets.bottom, insets.trailing);
        AuxiliaryFrame result;
        result.frame = frame;
        result.elementKind = item->elementKind();
        result.index = index;
        result.zIndex = item->zIndex();
        result.pins = item->pinToVisibleBounds();
        result.alignment = alignment;
        result.estimatedWidth = layoutSize.widthDimension.isEstimated();
        result.estimatedHeight = layoutSize.heightDimension.isEstimated();
        frames_.push_back(result);
        if (item->extendsBoundary()) {
            const double low = std::min(minimum(extended, layoutAxis), minimum(space, layoutAxis));
            const double high = std::max(maximum(extended, layoutAxis), maximum(space, layoutAxis));
            component(extended.origin, layoutAxis) = low;
            component(extended.size, layoutAxis) = high - low;
        }
    }
    hostContentOffset_ = {primary.origin.x - extended.origin.x, primary.origin.y - extended.origin.y};
    contentSize_ = extended.size;
    for (auto &frame : frames_) {
        frame.frame = offsetRect(frame.frame, hostContentOffset_);
    }
}

bool AuxiliaryItemSolver::hasPinnedItems() const {
    return std::any_of(frames_.begin(), frames_.end(), [](const AuxiliaryFrame &frame) {
        return frame.pins;
    });
}

long pinnedZIndex(long zIndex) {
    return zIndex + 1000000000;
}

std::vector<PinnedFrame> pinnedNonOverlappingFrames(
    const std::vector<AuxiliaryFrame> &frames, ipr::Rect pinningRect, ipr::Rect visibleRect
) {
    std::vector<PinnedFrame> result;
    result.reserve(frames.size());
    const auto visible = geometry::intersection(pinningRect, visibleRect);
    std::vector<size_t> moved;
    for (size_t index = 0; index < frames.size(); ++index) {
        const auto &source = frames[index];
        PinnedFrame pinned{source.frame, source.zIndex};
        if (!source.pins || !visible) {
            result.push_back(pinned);
            continue;
        }
        if (geometry::contains(visibleRect, source.frame)) {
            pinned.zIndex = pinnedZIndex(source.zIndex);
            result.push_back(pinned);
            continue;
        }
        auto &frame = pinned.frame;
        const auto alignment = source.alignment;
        if (pinsToTop(alignment) && geometry::minY(frame) < geometry::minY(*visible)) {
            frame.origin.y = geometry::minY(*visible);
        } else if (
            pinsToBottom(alignment) && geometry::minY(frame) > geometry::minY(*visible) &&
            geometry::maxY(frame) > geometry::maxY(*visible)
        ) {
            frame.origin.y = geometry::maxY(*visible) - frame.size.height;
        }
        if (geometry::minY(frame) < geometry::minY(pinningRect)) {
            frame.origin.y = geometry::minY(pinningRect);
        } else if (geometry::maxY(frame) > geometry::maxY(pinningRect)) {
            frame.origin.y = geometry::maxY(pinningRect) - frame.size.height;
        }
        if (pinsToLeading(alignment) && geometry::minX(frame) < geometry::minX(*visible)) {
            frame.origin.x = geometry::minX(*visible);
        } else if (
            pinsToTrailing(alignment) && geometry::minX(frame) > geometry::minX(*visible) &&
            geometry::maxX(frame) > geometry::maxX(*visible)
        ) {
            frame.origin.x = geometry::maxX(*visible) - frame.size.width;
        }
        if (geometry::minX(frame) < geometry::minX(pinningRect)) {
            frame.origin.x = geometry::minX(pinningRect);
        } else if (geometry::maxX(frame) > geometry::maxX(pinningRect)) {
            frame.origin.x = geometry::maxX(pinningRect) - frame.size.width;
        }
        if (std::abs(frame.origin.x - source.frame.origin.x) > 0.001 ||
            std::abs(frame.origin.y - source.frame.origin.y) > 0.001) {
            pinned.zIndex = pinnedZIndex(source.zIndex);
            moved.push_back(index);
        }
        result.push_back(pinned);
    }
    // Pinned frames on the same edge stack instead of overlapping.
    const auto stack = [&](auto matches, auto place) {
        std::optional<size_t> previous;
        for (const auto index : moved) {
            if (!matches(frames[index].alignment)) {
                continue;
            }
            if (previous && result[*previous].zIndex == result[index].zIndex &&
                geometry::intersects(result[*previous].frame, result[index].frame)) {
                place(result[*previous].frame, result[index].frame);
            }
            previous = index;
        }
    };
    stack(pinsToTop, [](const ipr::Rect &previous, ipr::Rect &frame) {
        frame.origin.y = geometry::maxY(previous);
    });
    stack(pinsToBottom, [](const ipr::Rect &previous, ipr::Rect &frame) {
        frame.origin.y = previous.origin.y - frame.size.height;
    });
    stack(pinsToLeading, [](const ipr::Rect &previous, ipr::Rect &frame) {
        frame.origin.x = geometry::maxX(previous);
    });
    stack(pinsToTrailing, [](const ipr::Rect &previous, ipr::Rect &frame) {
        frame.origin.x = previous.origin.x - frame.size.width;
    });
    return result;
}

// MARK: - Section solution

void SectionSolution::solve(const SectionSolveInput &input) {
    section_ = input.section;
    itemCount_ = input.itemCount;
    layoutAxis_ = input.layoutAxis;
    orthogonal_ = section_->scrollsOrthogonally();
    solverAxis_ = orthogonal_ ? orthogonal(layoutAxis_) : layoutAxis_;
    interGroupSpacing_ = section_->interGroupSpacing();
    template_ = {};
    templateKindCounts_.clear();
    estimatedGroups_.clear();
    itemSupplementaryKinds_.clear();
    itemsPerGroup_ = 0;
    groupExtent_ = 0;
    lastGroupExtent_ = 0;
    fixedGroupCount_ = 0;
    error_.clear();

    const auto &group = *section_->group();
    collectItemSupplementaryKinds(group, itemSupplementaryKinds_);
    estimated_ = containsEstimatedDimension(group);
    for (const auto &item : section_->boundarySupplementaryItems()) {
        estimated_ = estimated_ || item->layoutSize().widthDimension.isEstimated() ||
                     item->layoutSize().heightDimension.isEstimated();
    }
    const auto &insets = section_->contentInsets();
    const Axis crossSolverAxis = orthogonal(solverAxis_);
    // _sectionContainer: the section's insets narrow the groups only across the axis they repeat along.
    const CollectionLayoutContainer groupContainer{
        input.container.contentSize, insetsAcross(insets, solverAxis_)
    };
    SolveParameters parameters;
    parameters.sectionAxis = solverAxis_;
    parameters.displayScale = input.displayScale;
    parameters.traits = input.traits;
    parameters.largestKnownItemSize = input.largestPreferredItemSize;

    ipr::Size primarySize;
    if (itemCount_ > 0 && !estimated_) {
        template_ = solveItem(group, groupContainer, parameters, unlimitedFrameCount, 0);
        error_ = template_.error;
        itemsPerGroup_ = template_.error.empty() ? template_.itemFrameCount : 0;
        if (itemsPerGroup_ > 0) {
            for (const auto &frame : template_.frames) {
                if (frame.kind == FrameResult::Kind::Supplementary) {
                    ++templateKindCounts_[frame.elementKind];
                }
            }
            groupExtent_ = component(template_.layoutSize, solverAxis_);
            const size_t full = itemCount_ / itemsPerGroup_;
            const size_t remainder = itemCount_ % itemsPerGroup_;
            fixedGroupCount_ = full + (remainder > 0 ? 1 : 0);
            lastGroupExtent_ = remainder == 0 ? groupExtent_
                               : isContainerSize(group.layoutSize())
                                   ? groupExtent_
                                   : partialExtent(template_, remainder, solverAxis_);
            component(primarySize, solverAxis_) =
                groupExtent_ * static_cast<double>(fixedGroupCount_ - 1) + lastGroupExtent_ +
                interGroupSpacing_ * static_cast<double>(fixedGroupCount_ - 1);
            component(primarySize, crossSolverAxis) = component(template_.layoutSize, crossSolverAxis);
        }
    } else if (itemCount_ > 0) {
        double offset = 0;
        size_t item = 0;
        std::map<std::string, size_t> kindBase;
        double cross = 0;
        while (item < itemCount_) {
            auto groupParameters = parameters;
            if (input.preferredItemSize) {
                groupParameters.preferredSizes =
                    [preferred = input.preferredItemSize, item, count = itemCount_](size_t index) {
                        return item + index < count ? preferred(item + index) : std::nullopt;
                    };
            }
            EstimatedGroup instance;
            instance.solution = solveItem(group, groupContainer, groupParameters, unlimitedFrameCount, 0);
            if (!instance.solution.error.empty() || instance.solution.itemFrameCount == 0) {
                error_ = instance.solution.error;
                break;
            }
            instance.firstItem = item;
            instance.itemCount = std::min(instance.solution.itemFrameCount, itemCount_ - item);
            instance.offset = offset;
            instance.extent = component(instance.solution.layoutSize, solverAxis_);
            if (instance.itemCount < instance.solution.itemFrameCount &&
                !isContainerSize(group.layoutSize())) {
                instance.extent = partialExtent(instance.solution, instance.itemCount, solverAxis_);
            }
            instance.kindBase = kindBase;
            for (const auto &frame : instance.solution.frames) {
                if (frame.kind == FrameResult::Kind::Supplementary) {
                    ++kindBase[frame.elementKind];
                }
            }
            cross = std::max(cross, component(instance.solution.layoutSize, crossSolverAxis));
            offset += instance.extent + interGroupSpacing_;
            item += instance.itemCount;
            estimatedGroups_.push_back(std::move(instance));
        }
        if (!estimatedGroups_.empty()) {
            component(primarySize, solverAxis_) = offset - interGroupSpacing_;
            component(primarySize, crossSolverAxis) = cross;
        }
    }
    primarySize_ = primarySize;

    // The geometry translator with the boundary items solved around the content.
    const ipr::Size insetSize{
        primarySize.width + insets.leading + insets.trailing, primarySize.height + insets.top + insets.bottom
    };
    auto hostContentSize = insetSize;
    const Axis crossAxis = orthogonal(layoutAxis_);
    component(hostContentSize, crossAxis) = component(input.supplementaryContainer.contentSize, crossAxis);
    CollectionLayoutContainer hostContainer = input.supplementaryContainer;
    if (section_->supplementariesFollowContentInsets()) {
        hostContainer.contentInsets = insetsAcross(insets, layoutAxis_);
    }
    auxiliary_.solve(
        section_->boundarySupplementaryItems(),
        hostContainer,
        hostContentSize,
        layoutAxis_,
        input.displayScale,
        input.preferredSupplementarySize
    );
    primaryOrigin_ = ipr::Point{insets.leading, insets.top} + auxiliary_.hostContentOffset();
    contentSizeIncludingAuxiliaries_ = {
        std::max(insetSize.width, auxiliary_.contentSize().width),
        std::max(insetSize.height, auxiliary_.contentSize().height),
    };
}

double SectionSolution::groupDimension() const {
    if (!estimated_) {
        return itemsPerGroup_ > 0 ? groupExtent_ + interGroupSpacing_ : 0;
    }
    return estimatedGroups_.empty() ? 0 : estimatedGroups_.front().extent + interGroupSpacing_;
}

size_t SectionSolution::groupCount() const {
    return estimated_ ? estimatedGroups_.size() : fixedGroupCount_;
}

SectionSolution::GroupInstance SectionSolution::groupAt(size_t index) const {
    GroupInstance group;
    group.index = index;
    if (estimated_) {
        const auto &instance = estimatedGroups_[index];
        group.firstItem = instance.firstItem;
        group.itemCount = instance.itemCount;
        group.offset = instance.offset;
        group.solution = &instance.solution;
        return group;
    }
    group.firstItem = index * itemsPerGroup_;
    group.itemCount = std::min(itemsPerGroup_, itemCount_ - group.firstItem);
    group.offset = static_cast<double>(index) * (groupExtent_ + interGroupSpacing_);
    group.solution = &template_;
    return group;
}

size_t SectionSolution::groupIndexAtPosition(double position) const {
    const size_t count = groupCount();
    if (count == 0 || position <= 0) {
        return 0;
    }
    if (!estimated_) {
        const double step = groupExtent_ + interGroupSpacing_;
        if (step <= 0) {
            return 0;
        }
        return std::min(count - 1, static_cast<size_t>(std::floor(position / step)));
    }
    const auto found = std::partition_point(
        estimatedGroups_.begin(), estimatedGroups_.end(), [&](const EstimatedGroup &group) {
            return group.offset + group.extent < position;
        }
    );
    return std::min(count - 1, static_cast<size_t>(found - estimatedGroups_.begin()));
}

size_t SectionSolution::groupIndexForItem(size_t item) const {
    if (!estimated_) {
        return itemsPerGroup_ > 0 ? item / itemsPerGroup_ : 0;
    }
    const auto found = std::partition_point(
        estimatedGroups_.begin(), estimatedGroups_.end(), [&](const EstimatedGroup &group) {
            return group.firstItem + group.itemCount <= item;
        }
    );
    return static_cast<size_t>(found - estimatedGroups_.begin());
}

size_t SectionSolution::kindBase(const GroupInstance &group, const std::string &kind) const {
    if (estimated_) {
        const auto &bases = estimatedGroups_[group.index].kindBase;
        const auto found = bases.find(kind);
        return found == bases.end() ? 0 : found->second;
    }
    const auto found = templateKindCounts_.find(kind);
    return found == templateKindCounts_.end() ? 0 : group.index * found->second;
}

ipr::Point SectionSolution::groupOrigin(const GroupInstance &group) const {
    return primaryOrigin_ + along(solverAxis_, group.offset);
}

SolvedElement SectionSolution::makeElement(
    const FrameResult &frame, const GroupInstance &group, size_t index, size_t section, ipr::Point origin
) const {
    SolvedElement element;
    element.frame = offsetRect(frame.frame, groupOrigin(group) + origin);
    element.zIndex = frame.zIndex;
    element.estimatedWidth = frame.estimatedWidth;
    element.estimatedHeight = frame.estimatedHeight;
    if (frame.kind == FrameResult::Kind::Item) {
        element.category = CollectionElementCategory::Cell;
        element.indexPath = {section, group.firstItem + frame.index};
    } else {
        element.category = CollectionElementCategory::SupplementaryView;
        element.elementKind = frame.elementKind;
        element.indexPath = {section, kindBase(group, frame.elementKind) + index};
    }
    // Cells and supplementary views of a section with a background stay above it.
    if (!section_->decorationItems().empty()) {
        element.zIndex = std::max(element.zIndex, 1L);
    }
    return element;
}

void SectionSolution::appendGroupElements(
    const GroupInstance &group,
    ipr::Rect rect,
    size_t section,
    ipr::Point origin,
    std::vector<SolvedElement> &result
) const {
    const auto groupPoint = groupOrigin(group);
    const auto globalRect = offsetRect(rect, origin);
    std::map<std::string, size_t> kindIndices;
    for (const auto &frame : group.solution->frames) {
        size_t kindIndex = 0;
        if (frame.kind == FrameResult::Kind::Supplementary) {
            kindIndex = kindIndices[frame.elementKind]++;
        }
        // A partial last group shows only its first items.
        if (frame.kind == FrameResult::Kind::Decoration || frame.index >= group.itemCount) {
            continue;
        }
        if (!geometry::intersects(offsetRect(frame.frame, groupPoint), rect)) {
            continue;
        }
        result.push_back(makeElement(frame, group, kindIndex, section, origin));
        if (frame.kind == FrameResult::Kind::Item) {
            for (const auto &decoration : section_->itemDecorations()) {
                auto element = itemDecorationElement(result.back(), decoration);
                if (geometry::intersects(element.frame, globalRect)) {
                    result.push_back(std::move(element));
                }
            }
        }
    }
}

SolvedElement
itemDecorationElement(const SolvedElement &item, const CollectionLayoutItemDecoration &decoration) {
    // Anchored to the item's top or bottom edge at zero offset, as wide as the item.
    SolvedElement element;
    element.category = CollectionElementCategory::DecorationView;
    element.elementKind = decoration.elementKind;
    element.indexPath = item.indexPath;
    const auto &frame = item.frame;
    element.frame = {
        frame.origin.x,
        decoration.bottom ? frame.origin.y + frame.size.height - decoration.thickness : frame.origin.y,
        frame.size.width,
        decoration.thickness,
    };
    element.zIndex = decoration.zIndex;
    return element;
}

void SectionSolution::queryItemElements(
    ipr::Rect rect, size_t section, ipr::Point origin, std::vector<SolvedElement> &result
) const {
    const size_t count = groupCount();
    if (count == 0) {
        return;
    }
    const double low = minimum(rect, solverAxis_) - component(primaryOrigin_, solverAxis_);
    const double high = maximum(rect, solverAxis_) - component(primaryOrigin_, solverAxis_);
    // One group back: item supplementaries can hang outside their group.
    size_t index = groupIndexAtPosition(low);
    index = index > 0 ? index - 1 : 0;
    for (; index < count; ++index) {
        const auto group = groupAt(index);
        if (group.offset > high) {
            break;
        }
        appendGroupElements(group, rect, section, origin, result);
    }
}

std::optional<SolvedElement> SectionSolution::item(size_t item, size_t section, ipr::Point origin) const {
    if (item >= itemCount_ || groupCount() == 0) {
        return std::nullopt;
    }
    const size_t index = groupIndexForItem(item);
    if (index >= groupCount()) {
        return std::nullopt;
    }
    const auto group = groupAt(index);
    const size_t leaf = item - group.firstItem;
    for (const auto &frame : group.solution->frames) {
        if (frame.kind == FrameResult::Kind::Item && frame.index == leaf) {
            return makeElement(frame, group, 0, section, origin);
        }
    }
    return std::nullopt;
}

std::optional<SolvedElement> SectionSolution::itemSupplementary(
    const std::string &kind, size_t index, size_t section, ipr::Point origin
) const {
    const size_t count = groupCount();
    if (count == 0) {
        return std::nullopt;
    }
    size_t groupIndex = 0;
    if (!estimated_) {
        const auto found = templateKindCounts_.find(kind);
        if (found == templateKindCounts_.end() || found->second == 0) {
            return std::nullopt;
        }
        groupIndex = index / found->second;
    } else {
        const auto found = std::partition_point(
            estimatedGroups_.begin(), estimatedGroups_.end(), [&](const EstimatedGroup &group) {
                const auto base = group.kindBase.find(kind);
                return (base == group.kindBase.end() ? 0 : base->second) <= index;
            }
        );
        if (found == estimatedGroups_.begin()) {
            return std::nullopt;
        }
        groupIndex = static_cast<size_t>(found - estimatedGroups_.begin()) - 1;
    }
    if (groupIndex >= count) {
        return std::nullopt;
    }
    const auto group = groupAt(groupIndex);
    const size_t target = index - kindBase(group, kind);
    size_t kindIndex = 0;
    for (const auto &frame : group.solution->frames) {
        if (frame.kind != FrameResult::Kind::Supplementary || frame.elementKind != kind) {
            continue;
        }
        if (kindIndex++ == target) {
            if (frame.index >= group.itemCount) {
                return std::nullopt;
            }
            return makeElement(frame, group, target, section, origin);
        }
    }
    return std::nullopt;
}

// MARK: - Layout solver

void CompositionalLayoutSolver::solve(const LayoutSolveInput &input) {
    input_ = input;
    sections_.clear();
    sections_.resize(input.sections.size());
    pinnedFrames_.clear();
    const Axis layoutAxis = input.layoutAxis;
    const Axis crossAxis = orthogonal(layoutAxis);
    containerSizeDependentAxes_ = crossAxis;
    double offset = 0;
    bool nonEmptySeen = false;
    std::optional<ipr::Rect> contentRect;
    for (size_t index = 0; index < input.sections.size(); ++index) {
        auto &entry = sections_[index];
        const auto &section = input.sections[index];
        const size_t count = index < input.itemCounts.size() ? input.itemCounts[index] : 0;
        const auto reference = section->contentInsetsReference();
        const auto referenceInsets = input.insetsEnvironment.effectiveInsets(reference, layoutAxis);
        const auto supplementaryReference =
            section->supplementaryContentInsetsReference() != ContentInsetsReference::Automatic
                ? section->supplementaryContentInsetsReference()
                : reference;
        const auto supplementaryInsets =
            input.insetsEnvironment.effectiveInsets(supplementaryReference, layoutAxis);
        entry.container = {shrink(input.containerSize, referenceInsets), {}};
        const CollectionLayoutContainer supplementaryContainer{
            shrink(input.containerSize, supplementaryInsets), {}
        };
        entry.supplementaryShift = crossAxis == Axis::Horizontal
                                       ? supplementaryInsets.leading - referenceInsets.leading
                                       : supplementaryInsets.top - referenceInsets.top;
        if (std::abs(input.interSectionSpacing) >= epsilon && nonEmptySeen && count > 0) {
            offset += input.interSectionSpacing;
        }
        SectionSolveInput sectionInput;
        sectionInput.section = section;
        sectionInput.container = entry.container;
        sectionInput.supplementaryContainer = supplementaryContainer;
        sectionInput.layoutAxis = layoutAxis;
        sectionInput.itemCount = count;
        sectionInput.displayScale = input.displayScale;
        sectionInput.traits = input.traits;
        if (input.preferredItemSize) {
            sectionInput.preferredItemSize = [preferred = input.preferredItemSize, index](size_t item) {
                return preferred({index, item});
            };
        }
        if (input.preferredSupplementarySize) {
            sectionInput.preferredSupplementarySize = [preferred = input.preferredSupplementarySize,
                                                       index](const std::string &kind, size_t item) {
                return preferred(kind, {index, item});
            };
        }
        entry.solution.solve(sectionInput);
        containerSizeDependentAxes_ |= dependentAxes(*section->group());
        for (const auto &item : section->boundarySupplementaryItems()) {
            containerSizeDependentAxes_ |=
                compositionalLayout::containerSizeDependentAxes(item->layoutSize());
        }
        // _globalFrameForSolution.
        auto size = entry.solution.contentSizeIncludingAuxiliaries();
        if (entry.solution.isOrthogonal()) {
            component(size, crossAxis) = component(entry.container.contentSize, crossAxis);
        } else {
            component(size, crossAxis) =
                std::max(component(size, crossAxis), component(entry.container.contentSize, crossAxis));
        }
        entry.size = size;
        entry.origin =
            along(layoutAxis, offset) +
            along(crossAxis, crossAxis == Axis::Horizontal ? referenceInsets.leading : referenceInsets.top);
        const ipr::Rect frame{
            layoutAxis == Axis::Vertical ? 0 : offset,
            layoutAxis == Axis::Vertical ? offset : 0,
            size.width,
            size.height,
        };
        contentRect = contentRect ? geometry::unionRect(*contentRect, frame) : frame;
        offset += component(size, layoutAxis);
        nonEmptySeen = nonEmptySeen || count > 0;
    }
    const auto scale = input.displayScale > 0 ? input.displayScale : 1;
    const auto rounded = [&](ipr::Size size) {
        return ipr::Size{std::round(size.width * scale) / scale, std::round(size.height * scale) / scale};
    };
    ipr::Size sectionsSize = contentRect ? contentRect->size : ipr::Size{};
    globalOffset_ = {};
    globalAuxiliary_ = {};
    if (!input.globalSupplementaryItems.empty()) {
        const CollectionLayoutContainer rootContainer{input.containerSize, {}};
        auto hostSize = sectionsSize;
        component(hostSize, crossAxis) = component(rootContainer.effectiveContentSize(), crossAxis);
        globalAuxiliary_.solve(
            input.globalSupplementaryItems,
            rootContainer,
            hostSize,
            layoutAxis,
            input.displayScale,
            [preferred = input.preferredSupplementarySize](const std::string &kind, size_t index)
                -> std::optional<ipr::Size> {
                return preferred ? preferred(kind, {index, IndexPath::NotFound}) : std::nullopt;
            }
        );
        for (const auto &item : input.globalSupplementaryItems) {
            containerSizeDependentAxes_ |=
                compositionalLayout::containerSizeDependentAxes(item->layoutSize());
        }
        globalOffset_ = globalAuxiliary_.hostContentOffset();
        for (auto &entry : sections_) {
            entry.origin = entry.origin + globalOffset_;
        }
        contentSize_ = rounded(globalAuxiliary_.contentSize());
    } else {
        contentSize_ = rounded(sectionsSize);
    }
}

std::pair<size_t, size_t> CompositionalLayoutSolver::sectionRange(double low, double high) const {
    const Axis axis = input_.layoutAxis;
    const auto first =
        std::partition_point(sections_.begin(), sections_.end(), [&](const SectionEntry &entry) {
            return component(entry.origin, axis) + component(entry.size, axis) < low;
        });
    const auto last = std::partition_point(first, sections_.end(), [&](const SectionEntry &entry) {
        return component(entry.origin, axis) <= high;
    });
    return {static_cast<size_t>(first - sections_.begin()), static_cast<size_t>(last - sections_.begin())};
}

SolvedElement CompositionalLayoutSolver::boundaryElement(
    const AuxiliaryFrame &frame, size_t section, ipr::Point origin
) const {
    SolvedElement element;
    element.category = CollectionElementCategory::SupplementaryView;
    element.elementKind = frame.elementKind;
    element.frame = offsetRect(frame.frame, origin);
    element.zIndex = frame.zIndex;
    element.estimatedWidth = frame.estimatedWidth;
    element.estimatedHeight = frame.estimatedHeight;
    if (section == IndexPath::NotFound) {
        element.indexPath = {frame.index, IndexPath::NotFound};
        return element;
    }
    element.indexPath = {section, frame.index};
    const auto &entry = sections_[section];
    element.frame = offsetRect(element.frame, along(orthogonal(input_.layoutAxis), entry.supplementaryShift));
    if (!entry.solution.section()->decorationItems().empty()) {
        element.zIndex = std::max(element.zIndex, 1L);
    }
    return element;
}

void CompositionalLayoutSolver::appendSectionElements(
    size_t section, ipr::Rect rect, std::vector<SolvedElement> &result
) const {
    const auto &entry = sections_[section];
    const auto &solution = entry.solution;
    ipr::Rect local = offsetRect(rect, {-entry.origin.x, -entry.origin.y});
    // Background decorations cover the section for any query that reaches it.
    const auto &decorations = solution.section()->decorationItems();
    for (size_t index = 0; index < decorations.size(); ++index) {
        if (auto element = decoration(decorations[index]->elementKind(), {section, index})) {
            result.push_back(std::move(*element));
        }
    }
    solution.queryItemElements(local, section, entry.origin, result);
    const auto &frames = solution.boundaryFrames();
    for (size_t index = 0; index < frames.size(); ++index) {
        auto element = boundaryElement(frames[index], section, entry.origin);
        const auto pinned = pinnedFrames_.find({section, index});
        if (pinned != pinnedFrames_.end()) {
            element.frame = pinned->second.frame;
            element.zIndex = pinned->second.zIndex;
        }
        if (geometry::intersects(element.frame, rect)) {
            result.push_back(std::move(element));
        }
    }
}

std::vector<SolvedElement> CompositionalLayoutSolver::queryElements(
    ipr::Rect rect, const std::map<size_t, ipr::Point> &orthogonalOffsets
) const {
    std::vector<SolvedElement> result;
    const auto &globalFrames = globalAuxiliary_.frames();
    for (size_t index = 0; index < globalFrames.size(); ++index) {
        auto element = boundaryElement(globalFrames[index], IndexPath::NotFound, {});
        const auto pinned = pinnedFrames_.find({IndexPath::NotFound, index});
        if (pinned != pinnedFrames_.end()) {
            element.frame = pinned->second.frame;
            element.zIndex = pinned->second.zIndex;
        }
        if (geometry::intersects(element.frame, rect)) {
            result.push_back(std::move(element));
        }
    }
    const Axis axis = input_.layoutAxis;
    const auto [first, last] = sectionRange(minimum(rect, axis), maximum(rect, axis));
    for (size_t section = first; section < last; ++section) {
        const auto &entry = sections_[section];
        if (!entry.solution.isOrthogonal()) {
            appendSectionElements(section, rect, result);
            continue;
        }
        // _attributesQueryInfosForQueryRect:: an orthogonal section's items are queried where its scroll
        // view shows them; frames stay in unscrolled content coordinates.
        std::vector<SolvedElement> sectionResult;
        appendSectionElements(section, rect, sectionResult);
        const auto found = orthogonalOffsets.find(section);
        if (found != orthogonalOffsets.end() && found->second != ipr::Point{}) {
            std::erase_if(sectionResult, [](const SolvedElement &element) {
                return element.category == CollectionElementCategory::Cell;
            });
            const auto &kinds = entry.solution.itemSupplementaryKinds();
            const auto &decorations = entry.solution.section()->itemDecorations();
            std::erase_if(sectionResult, [&](const SolvedElement &element) {
                if (element.category == CollectionElementCategory::DecorationView) {
                    return std::any_of(decorations.begin(), decorations.end(), [&](const auto &decoration) {
                        return decoration.elementKind == element.elementKind;
                    });
                }
                return element.category == CollectionElementCategory::SupplementaryView &&
                       std::find(kinds.begin(), kinds.end(), element.elementKind) != kinds.end();
            });
            const auto scrolled = offsetRect(rect, found->second);
            entry.solution.queryItemElements(
                offsetRect(scrolled, {-entry.origin.x, -entry.origin.y}), section, entry.origin, sectionResult
            );
        }
        result.insert(
            result.end(),
            std::make_move_iterator(sectionResult.begin()),
            std::make_move_iterator(sectionResult.end())
        );
    }
    return result;
}

std::optional<SolvedElement> CompositionalLayoutSolver::item(const IndexPath &indexPath) const {
    if (indexPath.section >= sections_.size()) {
        return std::nullopt;
    }
    const auto &entry = sections_[indexPath.section];
    return entry.solution.item(indexPath.item, indexPath.section, entry.origin);
}

std::optional<SolvedElement>
CompositionalLayoutSolver::supplementary(const std::string &kind, const IndexPath &indexPath) const {
    if (indexPath.item == IndexPath::NotFound) {
        const auto &frames = globalAuxiliary_.frames();
        for (size_t index = 0; index < frames.size(); ++index) {
            if (frames[index].elementKind == kind && frames[index].index == indexPath.section) {
                auto element = boundaryElement(frames[index], IndexPath::NotFound, {});
                const auto pinned = pinnedFrames_.find({IndexPath::NotFound, index});
                if (pinned != pinnedFrames_.end()) {
                    element.frame = pinned->second.frame;
                    element.zIndex = pinned->second.zIndex;
                }
                return element;
            }
        }
        return std::nullopt;
    }
    if (indexPath.section >= sections_.size()) {
        return std::nullopt;
    }
    const auto &entry = sections_[indexPath.section];
    const auto &frames = entry.solution.boundaryFrames();
    for (size_t index = 0; index < frames.size(); ++index) {
        if (frames[index].elementKind == kind && frames[index].index == indexPath.item) {
            auto element = boundaryElement(frames[index], indexPath.section, entry.origin);
            const auto pinned = pinnedFrames_.find({indexPath.section, index});
            if (pinned != pinnedFrames_.end()) {
                element.frame = pinned->second.frame;
                element.zIndex = pinned->second.zIndex;
            }
            return element;
        }
    }
    return entry.solution.itemSupplementary(kind, indexPath.item, indexPath.section, entry.origin);
}

std::optional<SolvedElement>
CompositionalLayoutSolver::decoration(const std::string &kind, const IndexPath &indexPath) const {
    if (indexPath.section >= sections_.size()) {
        return std::nullopt;
    }
    const auto &solution = sections_[indexPath.section].solution;
    for (const auto &decoration : solution.section()->itemDecorations()) {
        if (decoration.elementKind == kind) {
            const auto owner = item(indexPath);
            return owner ? std::optional(itemDecorationElement(*owner, decoration)) : std::nullopt;
        }
    }
    const auto &decorations = solution.section()->decorationItems();
    if (indexPath.item >= decorations.size() || decorations[indexPath.item]->elementKind() != kind) {
        return std::nullopt;
    }
    const auto &item = *decorations[indexPath.item];
    const auto insets = item.contentInsets();
    SolvedElement element;
    element.category = CollectionElementCategory::DecorationView;
    element.elementKind = kind;
    element.indexPath = indexPath;
    element.frame = geometry::inset(
        sectionLayoutFrame(indexPath.section), insets.top, insets.leading, insets.bottom, insets.trailing
    );
    element.zIndex = item.zIndex();
    return element;
}

ipr::Rect CompositionalLayoutSolver::sectionFrame(size_t section) const {
    const auto &entry = sections_[section];
    return {entry.origin.x, entry.origin.y, entry.size.width, entry.size.height};
}

ipr::Rect CompositionalLayoutSolver::sectionLayoutFrame(size_t section) const {
    // _layoutFrameIncludingContentInsets:YES supplementaries:YES clampingToContainer:YES.
    const auto &entry = sections_[section];
    auto size = entry.solution.contentSizeIncludingAuxiliaries();
    const Axis crossAxis = orthogonal(input_.layoutAxis);
    component(size, crossAxis) = component(entry.container.contentSize, crossAxis);
    return {entry.origin.x, entry.origin.y, size.width, size.height};
}

bool CompositionalLayoutSolver::hasPinnedItems() const {
    if (globalAuxiliary_.hasPinnedItems()) {
        return true;
    }
    return std::any_of(sections_.begin(), sections_.end(), [](const SectionEntry &entry) {
        return entry.solution.hasPinnedItems();
    });
}

std::map<std::string, std::vector<IndexPath>>
CompositionalLayoutSolver::updatePinnedItems(ipr::Rect visibleRect) {
    std::map<std::string, std::vector<IndexPath>> changed;
    std::map<std::pair<size_t, size_t>, PinnedFrame> pinned;
    const auto update = [&](size_t section,
                            const std::vector<AuxiliaryFrame> &frames,
                            ipr::Point origin,
                            ipr::Rect pinningRect) {
        std::vector<AuxiliaryFrame> global;
        global.reserve(frames.size());
        for (const auto &frame : frames) {
            auto copy = frame;
            const auto element = boundaryElement(frame, section, origin);
            copy.frame = element.frame;
            copy.zIndex = element.zIndex;
            global.push_back(copy);
        }
        const auto result = pinnedNonOverlappingFrames(global, pinningRect, visibleRect);
        for (size_t index = 0; index < frames.size(); ++index) {
            if (!frames[index].pins) {
                continue;
            }
            pinned[{section, index}] = result[index];
            const auto previous = pinnedFrames_.find({section, index});
            const bool same = previous != pinnedFrames_.end() &&
                              previous->second.frame == result[index].frame &&
                              previous->second.zIndex == result[index].zIndex;
            if (!same) {
                changed[frames[index].elementKind].push_back(
                    section == IndexPath::NotFound ? IndexPath{frames[index].index, IndexPath::NotFound}
                                                   : IndexPath{section, frames[index].index}
                );
            }
        }
    };
    if (globalAuxiliary_.hasPinnedItems()) {
        update(
            IndexPath::NotFound,
            globalAuxiliary_.frames(),
            {},
            {0, 0, contentSize_.width, contentSize_.height}
        );
    }
    for (size_t section = 0; section < sections_.size(); ++section) {
        if (sections_[section].solution.hasPinnedItems()) {
            update(
                section,
                sections_[section].solution.boundaryFrames(),
                sections_[section].origin,
                sectionFrame(section)
            );
        }
    }
    pinnedFrames_ = std::move(pinned);
    return changed;
}

bool CompositionalLayoutSolver::hasOrthogonalSections() const {
    return std::any_of(sections_.begin(), sections_.end(), [](const SectionEntry &entry) {
        return entry.solution.isOrthogonal();
    });
}

ipr::Rect CompositionalLayoutSolver::orthogonalScrollViewFrame(size_t section) const {
    // orthogonalScrollViewLayoutFrame: the primary content, clamped to the container less the section's
    // insets across the scroll axis.
    const auto &entry = sections_[section];
    auto frame = offsetRect(entry.solution.primaryContentFrame(), entry.origin);
    const Axis crossAxis = orthogonal(input_.layoutAxis);
    const auto [before, after] = insetsAlong(entry.solution.section()->contentInsets(), crossAxis);
    component(frame.size, crossAxis) =
        std::max(0.0, component(entry.container.contentSize, crossAxis) - before - after);
    return frame;
}

ipr::Rect CompositionalLayoutSolver::orthogonalContentFrame(size_t section) const {
    const auto &entry = sections_[section];
    return offsetRect(entry.solution.primaryContentFrame(), entry.origin);
}

double CompositionalLayoutSolver::centeringInset(size_t section) const {
    const auto &solution = sections_[section].solution;
    if (solution.section()->orthogonalScrollingBehavior() !=
        CollectionLayoutSectionOrthogonalScrollingBehavior::GroupPagingCentered) {
        return 0;
    }
    const Axis axis = solution.solverAxis();
    const double frameSize = component(orthogonalScrollViewFrame(section).size, axis);
    const double value =
        (solution.section()->interGroupSpacing() + frameSize - solution.groupDimension()) / 2;
    return geometry::roundToScale(value, input_.displayScale > 0 ? input_.displayScale : 1);
}

ipr::Point CompositionalLayoutSolver::validatedOrthogonalOffset(
    size_t section, ipr::Point proposed, ipr::Point current
) const {
    using Behavior = CollectionLayoutSectionOrthogonalScrollingBehavior;
    const auto &solution = sections_[section].solution;
    const auto behavior = solution.section()->orthogonalScrollingBehavior();
    if (behavior == Behavior::None) {
        return proposed;
    }
    const Axis axis = solution.solverAxis();
    const double frameSize = component(orthogonalScrollViewFrame(section).size, axis);
    const double contentSize = component(orthogonalContentFrame(section).size, axis);
    const double shift = centeringInset(section);
    const double limit = std::max(0.0, contentSize - frameSize + 2 * shift);
    const double direction = component(proposed, axis) - component(current, axis);
    const auto snap = [&](double value, double step) {
        if (step > 0) {
            double page = value / step;
            page = direction > 0   ? std::ceil(page - 0.005)
                   : direction < 0 ? std::floor(page + 0.005)
                                   : std::round(page);
            value = std::max(page, 0.0) * step;
        }
        return std::clamp(value, 0.0, limit);
    };
    double value = component(proposed, axis);
    switch (behavior) {
        case Behavior::Continuous:
            value = snap(value, 0);
            break;
        case Behavior::ContinuousGroupLeadingBoundary:
        case Behavior::GroupPaging:
            value = snap(value, solution.groupDimension());
            break;
        case Behavior::Paging:
            value = snap(value, frameSize);
            break;
        case Behavior::GroupPagingCentered:
            value = snap(value + shift, solution.groupDimension()) - shift;
            break;
        case Behavior::None:
            break;
    }
    auto result = proposed;
    component(result, axis) =
        geometry::roundToScale(value, input_.displayScale > 0 ? input_.displayScale : 1);
    component(result, orthogonal(axis)) = 0;
    return result;
}

} // namespace uiui::detail::compositionalLayout
