//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Source/Views/CollectionViewCompositionalLayout/Internal/ItemSolver.h"
#include "UiUi/Views/CollectionView/CollectionViewLayout.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionLayoutSection.h"
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace uiui::detail::compositionalLayout {

struct ContentInsetsEnvironment {
    ContentInsetsReference reference = ContentInsetsReference::SafeArea;
    DirectionalEdgeInsets safeArea;
    DirectionalEdgeInsets layoutMargins;
    DirectionalEdgeInsets readableContent;

    // _effectiveInsetsForInsetsReference:minimumInsets:layoutAxis:: only the edges across the scroll axis
    // take the reference insets.
    DirectionalEdgeInsets effectiveInsets(ContentInsetsReference reference, Axis layoutAxis) const;

    bool operator==(const ContentInsetsEnvironment &) const = default;
};

// A solved element in collection view content coordinates, before pixel rounding.
struct SolvedElement {
    CollectionElementCategory category = CollectionElementCategory::Cell;
    std::string elementKind;
    IndexPath indexPath;
    ipr::Rect frame;
    long zIndex = 0;
    bool estimatedWidth = false;
    bool estimatedHeight = false;
};

// The element of an item decoration for the solved item it is attached to.
SolvedElement
itemDecorationElement(const SolvedElement &item, const CollectionLayoutItemDecoration &decoration);

// One boundary supplementary item solved against its host.
struct AuxiliaryFrame {
    ipr::Rect frame;
    std::string elementKind;
    size_t index = 0;
    long zIndex = 0;
    bool pins = false;
    RectAlignment alignment = RectAlignment::None;
    bool estimatedWidth = false;
    bool estimatedHeight = false;
};

class AuxiliaryItemSolver {
    public:
    using PreferredSize = std::function<std::optional<ipr::Size>(const std::string &kind, size_t index)>;

    void solve(
        const std::vector<std::shared_ptr<CollectionLayoutBoundarySupplementaryItem>> &items,
        const CollectionLayoutContainer &hostContainer,
        ipr::Size hostContentSize,
        Axis layoutAxis,
        double displayScale,
        const PreferredSize &preferredSize
    );

    // Frames with the extended host's origin at zero.
    const std::vector<AuxiliaryFrame> &frames() const {
        return frames_;
    }

    // Where the host's own content starts within the extended rect.
    ipr::Point hostContentOffset() const {
        return hostContentOffset_;
    }

    ipr::Size contentSize() const {
        return contentSize_;
    }

    bool hasPinnedItems() const;

    private:
    std::vector<AuxiliaryFrame> frames_;
    ipr::Point hostContentOffset_;
    ipr::Size contentSize_;
};

// A pinned element's frame and z-index for the current visible rect.
struct PinnedFrame {
    ipr::Rect frame;
    long zIndex = 0;
};

// Keeps pinned frames inside the visible part of their pinning rect and stacks pinned frames that would
// overlap.
std::vector<PinnedFrame> pinnedNonOverlappingFrames(
    const std::vector<AuxiliaryFrame> &frames, ipr::Rect pinningRect, ipr::Rect visibleRect
);

// The zIndex UIKit gives a pinned boundary item (_pinningZIndex, raised above the content on iOS 26).
long pinnedZIndex(long zIndex);

// Everything a section is solved with.
struct SectionSolveInput {
    std::shared_ptr<CollectionLayoutSection> section;
    // The collection view's size less the reference insets across the scroll axis.
    CollectionLayoutContainer container;
    CollectionLayoutContainer supplementaryContainer;
    Axis layoutAxis = Axis::Vertical;
    size_t itemCount = 0;
    double displayScale = 1;
    TraitCollection traits;
    std::function<std::optional<ipr::Size>(size_t item)> preferredItemSize;
    AuxiliaryItemSolver::PreferredSize preferredSupplementarySize;
    ipr::Size largestPreferredItemSize;
};

// The solution of one section: the root group solved once and repeated arithmetically, or, when the
// section has estimated dimensions, solved per group with the measured sizes of its items. Frames are
// local to the section: (0, 0) is the top-left corner of the section including its insets and boundary
// supplementary items.
class SectionSolution {
    public:
    void solve(const SectionSolveInput &input);

    const std::shared_ptr<CollectionLayoutSection> &section() const {
        return section_;
    }

    size_t itemCount() const {
        return itemCount_;
    }

    Axis solverAxis() const {
        return solverAxis_;
    }

    bool isOrthogonal() const {
        return orthogonal_;
    }

    bool isEstimated() const {
        return estimated_;
    }

    // The groups' content, without the section's insets.
    ipr::Rect primaryContentFrame() const {
        return {primaryOrigin_.x, primaryOrigin_.y, primarySize_.width, primarySize_.height};
    }

    ipr::Size contentSizeIncludingAuxiliaries() const {
        return contentSizeIncludingAuxiliaries_;
    }

    // One group's extent along the solver axis plus the inter-group spacing (the paging step of
    // group-paging orthogonal sections).
    double groupDimension() const;

    const std::vector<AuxiliaryFrame> &boundaryFrames() const {
        return auxiliary_.frames();
    }

    bool hasPinnedItems() const {
        return auxiliary_.hasPinnedItems();
    }

    // Item-level supplementary kinds attached to the section's items or groups.
    const std::vector<std::string> &itemSupplementaryKinds() const {
        return itemSupplementaryKinds_;
    }

    // Items and item supplementaries with a local frame intersecting `rect`, placed at `origin` in
    // content coordinates.
    void queryItemElements(
        ipr::Rect rect, size_t section, ipr::Point origin, std::vector<SolvedElement> &result
    ) const;

    std::optional<SolvedElement> item(size_t item, size_t section, ipr::Point origin) const;

    std::optional<SolvedElement>
    itemSupplementary(const std::string &kind, size_t index, size_t section, ipr::Point origin) const;

    std::string error() const {
        return error_;
    }

    private:
    struct GroupInstance {
        size_t firstItem = 0;
        size_t itemCount = 0;
        double offset = 0;
        const ItemSolution *solution = nullptr;
        size_t index = 0;
    };

    size_t groupCount() const;

    GroupInstance groupAt(size_t index) const;

    // The first group whose extent reaches `position` along the solver axis.
    size_t groupIndexAtPosition(double position) const;

    size_t groupIndexForItem(size_t item) const;

    // The index of the group's first item supplementary of the kind.
    size_t kindBase(const GroupInstance &group, const std::string &kind) const;

    void appendGroupElements(
        const GroupInstance &group,
        ipr::Rect rect,
        size_t section,
        ipr::Point origin,
        std::vector<SolvedElement> &result
    ) const;

    SolvedElement makeElement(
        const FrameResult &frame, const GroupInstance &group, size_t index, size_t section, ipr::Point origin
    ) const;

    ipr::Point groupOrigin(const GroupInstance &group) const;

    std::shared_ptr<CollectionLayoutSection> section_;
    size_t itemCount_ = 0;
    Axis layoutAxis_ = Axis::Vertical;
    Axis solverAxis_ = Axis::Vertical;
    bool orthogonal_ = false;
    bool estimated_ = false;
    double interGroupSpacing_ = 0;
    // Fixed sections: the template group, its extent and its items per instance.
    ItemSolution template_;
    std::map<std::string, size_t> templateKindCounts_;
    size_t itemsPerGroup_ = 0;
    double groupExtent_ = 0;
    double lastGroupExtent_ = 0;
    size_t fixedGroupCount_ = 0;

    // Estimated sections: one solution per group instance.
    struct EstimatedGroup {
        size_t firstItem = 0;
        size_t itemCount = 0;
        double offset = 0;
        double extent = 0;
        ItemSolution solution;
        std::map<std::string, size_t> kindBase;
    };

    std::vector<EstimatedGroup> estimatedGroups_;
    std::vector<std::string> itemSupplementaryKinds_;
    ipr::Point primaryOrigin_;
    ipr::Size primarySize_;
    ipr::Size contentSizeIncludingAuxiliaries_;
    AuxiliaryItemSolver auxiliary_;
    std::string error_;
};

// Everything the layout is solved with.
struct LayoutSolveInput {
    ipr::Size containerSize;
    ContentInsetsEnvironment insetsEnvironment;
    TraitCollection traits;
    Axis layoutAxis = Axis::Vertical;
    double displayScale = 1;
    double interSectionSpacing = 0;
    std::vector<std::shared_ptr<CollectionLayoutBoundarySupplementaryItem>> globalSupplementaryItems;
    std::vector<std::shared_ptr<CollectionLayoutSection>> sections;
    std::vector<size_t> itemCounts;
    std::function<std::optional<ipr::Size>(const IndexPath &)> preferredItemSize;
    std::function<std::optional<ipr::Size>(const std::string &, const IndexPath &)>
        preferredSupplementarySize;
};

// Stacks the solved sections along the scroll axis, places the layout's global boundary items, and answers
// geometry queries in collection view content coordinates.
class CompositionalLayoutSolver {
    public:
    void solve(const LayoutSolveInput &input);

    const LayoutSolveInput &input() const {
        return input_;
    }

    ipr::Size contentSize() const {
        return contentSize_;
    }

    size_t numberOfSections() const {
        return sections_.size();
    }

    const SectionSolution &sectionSolution(size_t section) const {
        return sections_[section].solution;
    }

    // Elements intersecting `rect`. Orthogonal sections are queried at their scroll offsets.
    std::vector<SolvedElement>
    queryElements(ipr::Rect rect, const std::map<size_t, ipr::Point> &orthogonalOffsets) const;

    std::optional<SolvedElement> item(const IndexPath &indexPath) const;

    std::optional<SolvedElement> supplementary(const std::string &kind, const IndexPath &indexPath) const;

    std::optional<SolvedElement> decoration(const std::string &kind, const IndexPath &indexPath) const;

    // MARK: Pinning

    bool hasPinnedItems() const;

    // Moves pinned boundary items for the visible rect and returns the index paths whose frames changed,
    // by kind.
    std::map<std::string, std::vector<IndexPath>> updatePinnedItems(ipr::Rect visibleRect);

    // MARK: Orthogonal sections

    bool hasOrthogonalSections() const;

    // The section's descriptor frames: orthogonalScrollViewLayoutFrame and contentFrame.
    ipr::Rect orthogonalScrollViewFrame(size_t section) const;

    ipr::Rect orthogonalContentFrame(size_t section) const;

    // The proposed scroll offset (relative to the resting position) snapped for the section's behavior and
    // clamped to the content.
    ipr::Point validatedOrthogonalOffset(size_t section, ipr::Point proposed, ipr::Point current) const;

    // The extra inset on both scroll-axis edges that centers groups (groupPagingCentered).
    double centeringInset(size_t section) const;

    // The section's frame in content coordinates, including insets and boundary items.
    ipr::Rect sectionFrame(size_t section) const;

    // The background decoration frame of the section (the descriptor's layoutFrame).
    ipr::Rect sectionLayoutFrame(size_t section) const;

    Axis containerSizeDependentAxes() const {
        return containerSizeDependentAxes_;
    }

    private:
    struct SectionEntry {
        SectionSolution solution;
        // The origin of the section's local coordinates in content coordinates.
        ipr::Point origin;
        ipr::Size size;
        CollectionLayoutContainer container;
        // Where the supplementary container's local coordinates start relative to the section's.
        double supplementaryShift = 0;
    };

    SolvedElement boundaryElement(const AuxiliaryFrame &frame, size_t section, ipr::Point origin) const;

    // Sections whose extent along the scroll axis intersects [minimum, maximum].
    std::pair<size_t, size_t> sectionRange(double minimum, double maximum) const;

    void appendSectionElements(size_t section, ipr::Rect rect, std::vector<SolvedElement> &result) const;

    LayoutSolveInput input_;
    std::vector<SectionEntry> sections_;
    AuxiliaryItemSolver globalAuxiliary_;
    ipr::Point globalOffset_;
    ipr::Size contentSize_;
    Axis containerSizeDependentAxes_ = Axis::Neither;
    // Pinned frames for the last visible rect, by section (NotFound for global items) and frame index.
    std::map<std::pair<size_t, size_t>, PinnedFrame> pinnedFrames_;
};

} // namespace uiui::detail::compositionalLayout
