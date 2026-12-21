//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewCompositionalLayout/Internal/ItemSolver.h"
#include "Source/Views/CollectionView/Internal/Geometry.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutItem.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui::detail::compositionalLayout {
namespace {

using collectionView::geometry::floorToScale;
using collectionView::geometry::unionRect;

constexpr double epsilon = std::numeric_limits<double>::epsilon();

struct EdgePair {
    CollectionLayoutSpacing before;
    CollectionLayoutSpacing after;
};

EdgePair edges(const CollectionLayoutEdgeSpacing &spacing, Axis axis) {
    if (axis == Axis::Horizontal) {
        return {
            spacing.leading.value_or(CollectionLayoutSpacing{}),
            spacing.trailing.value_or(CollectionLayoutSpacing{})
        };
    }
    return {
        spacing.top.value_or(CollectionLayoutSpacing{}), spacing.bottom.value_or(CollectionLayoutSpacing{})
    };
}

bool estimatedAlong(const CollectionLayoutSize &size, Axis axis) {
    return (axis == Axis::Horizontal ? size.widthDimension : size.heightDimension).isEstimated();
}

ipr::Rect offset(const ipr::Rect &rect, ipr::Point by) {
    return {rect.origin.x + by.x, rect.origin.y + by.y, rect.size.width, rect.size.height};
}

// Item and group supplementary items anchored to the host rect.
void appendSupplementaries(
    const CollectionLayoutItem &host,
    ipr::Rect hostRect,
    size_t ownerIndex,
    const SolveParameters &parameters,
    ItemSolution &solution
) {
    const CollectionLayoutContainer container{hostRect.size, {}};
    for (const auto &supplementary : host.supplementaryItems()) {
        const auto size = effectiveSize(supplementary->layoutSize(), container, parameters.displayScale);
        auto frame = supplementary->containerAnchor().itemFrame(hostRect, size, supplementary->itemAnchor());
        const auto insets = supplementary->effectiveContentInsets();
        frame = {
            frame.origin.x + insets.leading,
            frame.origin.y + insets.top,
            frame.size.width - insets.leading - insets.trailing,
            frame.size.height - insets.top - insets.bottom,
        };
        FrameResult result;
        result.frame = frame;
        result.kind = FrameResult::Kind::Supplementary;
        result.index = ownerIndex;
        result.elementKind = supplementary->elementKind();
        result.zIndex = supplementary->zIndex();
        result.estimatedWidth = supplementary->layoutSize().widthDimension.isEstimated();
        result.estimatedHeight = supplementary->layoutSize().heightDimension.isEstimated();
        solution.frames.push_back(result);
    }
}

ItemSolution solveLeaf(
    const CollectionLayoutItem &item,
    const CollectionLayoutContainer &container,
    const SolveParameters &parameters
) {
    ItemSolution solution;
    const auto &layoutSize = item.layoutSize();
    auto size = effectiveSize(layoutSize, container, parameters.displayScale);
    if (parameters.preferredSizes) {
        if (const auto preferred = parameters.preferredSizes(0)) {
            if (layoutSize.widthDimension.isEstimated()) {
                size.width = preferred->width;
            }
            if (layoutSize.heightDimension.isEstimated()) {
                size.height = preferred->height;
            }
        }
    }
    if (layoutSize.widthDimension.isUniformAcrossSiblings() && parameters.largestKnownItemSize.width > 0) {
        size.width = parameters.largestKnownItemSize.width;
    }
    if (layoutSize.heightDimension.isUniformAcrossSiblings() && parameters.largestKnownItemSize.height > 0) {
        size.height = parameters.largestKnownItemSize.height;
    }
    const auto insets = item.effectiveContentInsets();
    FrameResult result;
    result.frame = {
        insets.leading,
        insets.top,
        size.width - insets.leading - insets.trailing,
        size.height - insets.top - insets.bottom
    };
    result.kind = FrameResult::Kind::Item;
    result.estimatedWidth = layoutSize.widthDimension.isEstimated();
    result.estimatedHeight = layoutSize.heightDimension.isEstimated();
    solution.frames.push_back(result);
    appendSupplementaries(item, {0, 0, size.width, size.height}, 0, parameters, solution);
    solution.itemFrameCount = 1;
    solution.layoutSize = size;
    solution.fittingFrame = {0, 0, size.width, size.height};
    return solution;
}

} // namespace

ipr::Size effectiveSize(
    const CollectionLayoutSize &size,
    const CollectionLayoutContainer &container,
    double displayScale,
    bool ignoringInsets
) {
    const auto insets = ignoringInsets ? DirectionalEdgeInsets{} : container.effectiveContentInsets();
    const auto resolve = [&](const CollectionLayoutDimension &dimension) {
        switch (dimension.semantic()) {
            case CollectionLayoutDimension::Semantic::FractionalWidth:
                return floorToScale(
                    dimension.dimension() * (container.contentSize.width - insets.leading - insets.trailing),
                    displayScale
                );
            case CollectionLayoutDimension::Semantic::FractionalHeight:
                return floorToScale(
                    dimension.dimension() * (container.contentSize.height - insets.top - insets.bottom),
                    displayScale
                );
            default:
                return dimension.dimension();
        }
    };
    return {resolve(size.widthDimension), resolve(size.heightDimension)};
}

Axis containerSizeDependentAxes(const CollectionLayoutSize &size) {
    Axis axes = Axis::Neither;
    for (const auto &dimension : {size.widthDimension, size.heightDimension}) {
        if (dimension.isFractionalWidth()) {
            axes |= Axis::Horizontal;
        }
        if (dimension.isFractionalHeight()) {
            axes |= Axis::Vertical;
        }
    }
    return axes;
}

bool containsEstimatedDimension(const CollectionLayoutItem &item) {
    if (item.layoutSize().widthDimension.isEstimated() || item.layoutSize().heightDimension.isEstimated()) {
        return true;
    }
    if (const auto *group = dynamic_cast<const CollectionLayoutGroup *>(&item)) {
        for (const auto &subitem : group->subitems()) {
            if (containsEstimatedDimension(*subitem)) {
                return true;
            }
        }
    }
    return false;
}

ItemSolution solveItem(
    const CollectionLayoutItem &item,
    const CollectionLayoutContainer &container,
    const SolveParameters &parameters,
    size_t maxFrameCount,
    size_t depth
) {
    const auto *group = dynamic_cast<const CollectionLayoutGroup *>(&item);
    if (!group) {
        return solveLeaf(item, container, parameters);
    }
    ItemSolution solution;
    const auto &layoutSize = group->layoutSize();
    const auto groupSize = effectiveSize(layoutSize, container, parameters.displayScale);
    const Axis groupAxis = group->direction() == CollectionLayoutGroup::Direction::Horizontal
                               ? Axis::Horizontal
                               : Axis::Vertical;
    const Axis crossAxis = orthogonal(groupAxis);
    const bool estimatedAlongAxis = estimatedAlong(layoutSize, groupAxis);
    const CollectionLayoutContainer groupContainer{groupSize, group->effectiveContentInsets()};
    const auto available = groupContainer.effectiveContentSize();
    const auto groupInsets = groupContainer.effectiveContentInsets();
    double remaining = component(available, groupAxis);
    if (groupSize.width <= 0 || groupSize.height <= 0 || !(remaining > 0 || estimatedAlongAxis)) {
        solution.error =
            "There is no room for this CollectionLayoutGroup to fit into its parent group or section";
        return solution;
    }

    struct Child {
        ItemSolution solution;
        const CollectionLayoutItem *item = nullptr;
        size_t itemOffset = 0;
        ipr::Point origin;
    };

    std::vector<Child> children;
    if (group->direction() == CollectionLayoutGroup::Direction::Custom) {
        const CollectionLayoutEnvironment environment{groupContainer, parameters.traits};
        const auto items = group->customItemProvider()(environment);
        const size_t count = std::min(items.size(), maxFrameCount);
        for (size_t index = 0; index < count; ++index) {
            FrameResult result;
            result.frame = items[index].frame;
            result.index = index;
            result.zIndex = items[index].zIndex;
            solution.frames.push_back(result);
            solution.fittingFrame =
                index == 0 ? result.frame : unionRect(solution.fittingFrame, result.frame);
        }
        solution.itemFrameCount = count;
    } else {
        const auto spacing = group->interItemSpacing().value_or(CollectionLayoutSpacing{});
        const auto &subitems = group->subitems();
        size_t framesLeft = maxFrameCount;
        size_t framesUsed = 0;
        size_t subitemIndex = 0;
        size_t passes = 0;
        size_t placed = 0;
        double previousRemaining = remaining;
        while (framesLeft > 0) {
            const auto &subitem = *subitems[subitemIndex];
            auto childParameters = parameters;
            if (parameters.preferredSizes) {
                childParameters.preferredSizes = [preferred = parameters.preferredSizes,
                                                  framesUsed](size_t index) {
                    return preferred(index + framesUsed);
                };
            }
            auto child = solveItem(subitem, groupContainer, childParameters, framesLeft, depth + 1);
            if (!child.error.empty()) {
                solution.error = child.error;
                return solution;
            }
            const bool dependent = contains(containerSizeDependentAxes(subitem.layoutSize()), groupAxis);
            // Children sized relative to the group do not reserve the spacing before them.
            if (std::abs(spacing.spacing) >= epsilon && !children.empty() && !dependent) {
                remaining -= spacing.spacing;
            }
            remaining -= component(child.layoutSize, groupAxis);
            const auto childEdges = edges(subitem.edgeSpacing(), groupAxis);
            remaining -= childEdges.before.spacing + childEdges.after.spacing;
            const bool fits = group->count() > 0 || remaining >= -0.25 || estimatedAlongAxis;
            if (!fits) {
                if (children.empty()) {
                    solution.error = "CollectionLayoutGroup cannot fit even a single item in its container";
                    return solution;
                }
                break;
            }
            const size_t childFrames = std::min(child.itemFrameCount, framesLeft);
            children.push_back({std::move(child), &subitem, framesUsed, {}});
            framesUsed += childFrames;
            framesLeft -= childFrames;
            if (++subitemIndex == subitems.size()) {
                subitemIndex = 0;
                ++passes;
            }
            if (group->count() > 0) {
                if (++placed == group->count()) {
                    break;
                }
            } else if (estimatedAlongAxis && passes > 0) {
                break;
            }
            // A group that fills with subitems which take no room would never fill.
            if (childFrames == 0 ||
                (group->count() == 0 && !estimatedAlongAxis && remaining >= previousRemaining)) {
                break;
            }
            previousRemaining = remaining;
        }
        // _arrangeSolutionItems:alongLayoutAxis:forContainer:additionalLayoutOffset:interItemSpacing::
        // flexible edges and spacing share what is left of the group.
        double used = 0;
        size_t flexibleCount = spacing.isFlexible && children.size() > 1 ? children.size() - 1 : 0;
        for (const auto &child : children) {
            const auto childEdges = edges(child.item->edgeSpacing(), groupAxis);
            used += component(child.solution.layoutSize, groupAxis) + childEdges.before.spacing +
                    childEdges.after.spacing;
            flexibleCount += (childEdges.before.isFlexible ? 1 : 0) + (childEdges.after.isFlexible ? 1 : 0);
        }
        if (!children.empty()) {
            used += spacing.spacing * static_cast<double>(children.size() - 1);
        }
        const double extra =
            flexibleCount > 0 ? (component(available, groupAxis) - used) / static_cast<double>(flexibleCount)
                              : 0;
        const double gap = spacing.spacing + (spacing.isFlexible ? extra : 0);
        double position = groupAxis == Axis::Horizontal ? groupInsets.leading : groupInsets.top;
        for (size_t index = 0; index < children.size(); ++index) {
            auto &child = children[index];
            const auto childEdges = edges(child.item->edgeSpacing(), groupAxis);
            position += childEdges.before.spacing + (childEdges.before.isFlexible ? extra : 0);
            component(child.origin, groupAxis) = position;
            position += component(child.solution.layoutSize, groupAxis) + childEdges.after.spacing +
                        (childEdges.after.isFlexible ? extra : 0);
            if (index + 1 < children.size()) {
                position += gap;
            }
            // Across the group each child sits after its leading edge spacing; flexible edges center it.
            const auto crossEdges = edges(child.item->edgeSpacing(), crossAxis);
            const size_t crossFlexible =
                (crossEdges.before.isFlexible ? 1 : 0) + (crossEdges.after.isFlexible ? 1 : 0);
            const double crossExtra =
                crossFlexible > 0
                    ? (component(available, crossAxis) - component(child.solution.layoutSize, crossAxis) -
                       crossEdges.before.spacing - crossEdges.after.spacing) /
                          static_cast<double>(crossFlexible)
                    : 0;
            component(child.origin, crossAxis) =
                (crossAxis == Axis::Horizontal ? groupInsets.leading : groupInsets.top) +
                crossEdges.before.spacing + (crossEdges.before.isFlexible ? crossExtra : 0);
        }
        bool first = true;
        for (const auto &child : children) {
            for (auto frame : child.solution.frames) {
                frame.frame = offset(frame.frame, child.origin);
                if (frame.kind != FrameResult::Kind::Decoration) {
                    frame.index += child.itemOffset;
                }
                solution.frames.push_back(frame);
            }
            const ipr::Rect childRect{
                child.origin.x,
                child.origin.y,
                child.solution.layoutSize.width,
                child.solution.layoutSize.height
            };
            solution.fittingFrame = first ? childRect : unionRect(solution.fittingFrame, childRect);
            first = false;
        }
        solution.itemFrameCount = framesUsed;
    }

    solution.layoutSize = groupSize;
    if (layoutSize.widthDimension.isEstimated()) {
        solution.layoutSize.width =
            solution.fittingFrame.origin.x + solution.fittingFrame.size.width + groupInsets.trailing;
    }
    if (layoutSize.heightDimension.isEstimated()) {
        solution.layoutSize.height =
            solution.fittingFrame.origin.y + solution.fittingFrame.size.height + groupInsets.bottom;
    }
    appendSupplementaries(
        *group, {0, 0, solution.layoutSize.width, solution.layoutSize.height}, 0, parameters, solution
    );

    if (depth == 0) {
        // The root group's edge spacing: fixed amounts along the section axis add to its extent;
        // across it a flexible edge centers the group in the section.
        const Axis sectionAxis = parameters.sectionAxis;
        const Axis sectionCross = orthogonal(sectionAxis);
        const auto along = edges(group->edgeSpacing(), sectionAxis);
        const auto across = edges(group->edgeSpacing(), sectionCross);
        ipr::Point outer;
        component(outer, sectionAxis) = along.before.spacing;
        const size_t acrossFlexible = (across.before.isFlexible ? 1 : 0) + (across.after.isFlexible ? 1 : 0);
        const double acrossExtra = acrossFlexible > 0
                                       ? (component(container.effectiveContentSize(), sectionCross) -
                                          component(solution.layoutSize, sectionCross) -
                                          across.before.spacing - across.after.spacing) /
                                             static_cast<double>(acrossFlexible)
                                       : 0;
        component(outer, sectionCross) = across.before.spacing + (across.before.isFlexible ? acrossExtra : 0);
        if (outer != ipr::Point{}) {
            for (auto &frame : solution.frames) {
                frame.frame = offset(frame.frame, outer);
            }
            solution.fittingFrame = offset(solution.fittingFrame, outer);
        }
        component(solution.layoutSize, sectionAxis) += along.before.spacing + along.after.spacing;
    }
    return solution;
}

} // namespace uiui::detail::compositionalLayout
