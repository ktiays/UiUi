//
//  Created by ktiays on 2026/11/11.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Controllers/Presentation/Internal/SheetLayout.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace uiui::detail::sheet {
namespace {
constexpr double minimumSidePadding = 25;
constexpr double metricsCornerRadius = 10;
constexpr double metricsTopOffset = 10;
constexpr double topOffsetInCompactHeight = 8;
constexpr double perspectiveRatio = 0.5;
constexpr double capsuleSheetInset = 28;
constexpr double mediumSheetInset = 8;
constexpr double capsuleHeightThreshold = 100;
constexpr double minimumEdgeAttachedTop = 38;
constexpr double minimumEdgeAttachedBottom = 20;
constexpr double minimumFloating = 32;

double clamp01(double value) {
    return std::clamp(value, 0.0, 1.0);
}

double unlerp(double value, double from, double to) {
    return to == from ? (value >= to ? 1 : 0) : (value - from) / (to - from);
}

double lerp(double t, double from, double to) {
    return (1 - t) * from + t * to;
}
} // namespace

SheetLayout::SheetLayout(SheetLayoutInput input) : input_(std::move(input)) {
    const auto &traits = input_.traits;
    vC_ = traits.verticalSizeClass == UserInterfaceSizeClass::Compact;
    hC_ = traits.horizontalSizeClass == UserInterfaceSizeClass::Compact;
    // IsForcedFullScreen with none of the floating preferences; isFunctionallyFullScreen adds
    // wantsFullScreen, which a client sheet does not set.
    functionallyFullScreen_ = vC_ && !input_.wantsEdgeAttachedInCompactHeight;
    effectiveFloatingChrome_ =
        input_.floatingChrome && traits.userInterfaceIdiom != UserInterfaceIdiom::Mac && !functionallyFullScreen_;
    edgeAttached_ = computeEdgeAttached();
    stackFrame_ = computeStackAlignmentFrame();
    const auto &bounds = input_.containerBounds;
    if (functionallyFullScreen_) {
        fullFrame_ = bounds;
    } else if (effectiveFloatingChrome_) {
        const double d = additionalMargins(true).top - additionalMargins(false).top;
        fullFrame_ = stackFrame_;
        fullFrame_.size.height = stackFrame_.size.height + d;
        if (edgeAttached_) {
            fullFrame_.origin.y = stackFrame_.origin.y - d;
        } else {
            const double bottom = containerMargins().bottom + additionalMargins(true).bottom;
            fullFrame_.origin.y = std::min(
                bounds.origin.y + bounds.size.height - bottom - fullFrame_.size.height,
                stackFrame_.origin.y - d / 2
            );
        }
    } else {
        fullFrame_ = stackFrame_;
    }
    // MaximumDetentValue and fullDetentValue.
    maximumDetentValue_ = fullFrame_.size.height - (edgeAttached_ ? input_.safeArea.bottom : 0);
    fullDetentValue_ =
        maximumDetentValue_ +
        (edgeAttached_ ? fullFrame_.origin.y - input_.safeArea.top - additionalMargins(false).top : 0);
    dismissOffset_ = bounds.origin.y + bounds.size.height;
    resolveDetents();
    if (input_.currentOffset) {
        currentOffset_ = *input_.currentOffset;
    } else {
        currentOffset_ = input_.presented ? offsetForCurrentActiveDetent() : dismissOffset_;
    }
}

double SheetLayout::topOffset() const {
    if (vC_) {
        return topOffsetInCompactHeight;
    }
    if (input_.traits.userInterfaceIdiom == UserInterfaceIdiom::Phone && !input_.hasHomeButton && hC_) {
        return metricsTopOffset;
    }
    return metricsTopOffset / perspectiveRatio;
}

SheetLayout::Insets SheetLayout::containerMarginsWhenFloating() const {
    const auto &safe = input_.safeArea;
    Insets insets{safe.top, safe.left, safe.bottom, safe.right};
    if (input_.detents.size() == 1 || input_.detents.empty()) {
        insets.top = insets.bottom = std::max(safe.top, safe.bottom);
    }
    return insets;
}

SheetLayout::Insets SheetLayout::containerMargins() const {
    if (edgeAttached_) {
        const auto &safe = input_.safeArea;
        return {safe.top, safe.left, safe.bottom, safe.right};
    }
    return containerMarginsWhenFloating();
}

SheetLayout::Insets SheetLayout::additionalMarginsWhenFloating() const {
    return {topOffset(), minimumSidePadding, 0, minimumSidePadding};
}

SheetLayout::Insets SheetLayout::additionalMargins(bool includeTopOffset) const {
    if (!edgeAttached_) {
        auto margins = additionalMarginsWhenFloating();
        if (!includeTopOffset) {
            margins.top = 0;
        }
        return margins;
    }
    return {includeTopOffset ? topOffset() : 0, 0, 0, 0};
}

bool SheetLayout::computeEdgeAttached() const {
    const auto &bounds = input_.containerBounds;
    const auto container = containerMarginsWhenFloating();
    const auto additional = additionalMarginsWhenFloating();
    const double insetWidth = std::max(
        0.0, bounds.size.width - container.left - additional.left - container.right - additional.right
    );
    if (insetWidth < input_.preferredSize.width) {
        return true;
    }
    if (hC_) {
        return true;
    }
    return vC_;
}

ipr::Rect SheetLayout::computeStackAlignmentFrame() const {
    const auto &bounds = input_.containerBounds;
    const auto cm = containerMargins();
    const auto am = additionalMargins(true);
    const double left = cm.left + am.left;
    const double right = cm.right + am.right;
    const double available = std::max(0.0, bounds.size.width - left - right);
    const double anchorX = bounds.origin.x + left + available / 2;
    const double anchorY = bounds.origin.y + bounds.size.height / 2;
    if (edgeAttached_) {
        double width = available;
        if (input_.widthFollowsPreferredContentSizeWhenEdgeAttached &&
            !(hC_ && input_.traits.verticalSizeClass == UserInterfaceSizeClass::Regular)) {
            width = input_.preferredSize.width;
        }
        width = std::min(available, width);
        const double centerX = std::clamp(
            anchorX, bounds.origin.x + left + width / 2, bounds.origin.x + left + available - width / 2
        );
        const double y = bounds.origin.y + cm.top + am.top;
        const double height = bounds.origin.y + bounds.size.height - y - am.bottom;
        return {centerX - width / 2, y, width, std::max(0.0, height)};
    }
    const double top = cm.top + am.top;
    const double availableHeight = std::max(0.0, bounds.size.height - top - (cm.bottom + am.bottom));
    const double width = std::min(available, input_.preferredSize.width);
    const double fittingHeight = std::min(availableHeight, input_.preferredSize.height);
    double height =
        width * std::sqrt(2.0) < fittingHeight && input_.mode == 0 ? width * std::sqrt(2.0) : fittingHeight;
    if (input_.detents.size() > 1) {
        height = availableHeight;
    }
    const double centerX = std::clamp(
        anchorX, bounds.origin.x + left + width / 2, bounds.origin.x + left + available - width / 2
    );
    const double centerY = std::clamp(
        anchorY, bounds.origin.y + top + height / 2, bounds.origin.y + top + availableHeight - height / 2
    );
    return {centerX - width / 2, centerY - height / 2, width, height};
}

void SheetLayout::resolveDetents() {
    const auto &safe = input_.safeArea;
    const double fullMaxY = fullFrame_.origin.y + fullFrame_.size.height;
    const double largeOffset = fullMaxY - (edgeAttached_ ? safe.bottom : 0) - maximumDetentValue_;
    activeDetents_.clear();
    dimmingIndex_.reset();
    hasActiveFullDetent_ = false;
    if (functionallyFullScreen_) {
        activeDetents_.push_back({SheetPresentationController::largeDetentIdentifier, largeOffset});
        currentIndex_ = 0;
        dimmingIndex_ = 0;
        return;
    }
    SheetPresentationController::DetentResolutionContext context{
        maximumDetentValue_, input_.traits, input_.containerBounds.size.height
    };
    for (const auto &detent : input_.detents) {
        const auto resolved = detent.resolvedValue(context);
        if (!resolved) {
            continue;
        }
        const double value = std::min(*resolved, maximumDetentValue_);
        // The safe area below the sheet is included unless a floating-chrome sheet is capsule height.
        const double safeAreaFactor = value > capsuleHeightThreshold || !input_.floatingChrome ? 1 : 0;
        activeDetents_.push_back(
            {detent.identifier(), fullMaxY - (edgeAttached_ ? safe.bottom * safeAreaFactor : 0) - value}
        );
    }
    if (activeDetents_.empty()) {
        activeDetents_.push_back({SheetPresentationController::largeDetentIdentifier, largeOffset});
    }
    std::stable_sort(activeDetents_.begin(), activeDetents_.end(), [](const auto &a, const auto &b) {
        return a.offset < b.offset;
    });
    // The selected detent, else the one nearest the offset the person last chose, else the smallest.
    currentIndex_ = activeDetents_.size() - 1;
    bool selected = false;
    if (input_.selectedDetentIdentifier) {
        for (size_t i = 0; i < activeDetents_.size(); ++i) {
            if (activeDetents_[i].identifier == *input_.selectedDetentIdentifier) {
                currentIndex_ = i;
                selected = true;
                break;
            }
        }
    }
    if (!selected && input_.latestUserChosenOffset) {
        double best = std::numeric_limits<double>::infinity();
        for (size_t i = 0; i < activeDetents_.size(); ++i) {
            const double distance = std::abs(activeDetents_[i].offset - *input_.latestUserChosenOffset);
            if (distance < best) {
                best = distance;
                currentIndex_ = i;
            }
        }
    }
    // The default appearance prefers dimming visible: the dimming index starts at the smallest detent; the
    // largest undimmed detent moves it to the next larger one.
    dimmingIndex_ = activeDetents_.size() - 1;
    for (size_t i = 0; i < activeDetents_.size(); ++i) {
        if (input_.largestUndimmedDetentIdentifier &&
            activeDetents_[i].identifier == *input_.largestUndimmedDetentIdentifier) {
            if (i == 0) {
                dimmingIndex_.reset();
            } else {
                dimmingIndex_ = i - 1;
            }
        }
    }
}

double SheetLayout::offsetForCurrentActiveDetent() const {
    return activeDetents_[currentIndex_].offset;
}

double SheetLayout::roundToScale(double value) const {
    const double scale = input_.traits.displayScale > 0 ? input_.traits.displayScale : 1;
    return std::round(value * scale) / scale;
}

double SheetLayout::heightAtOffset(double offset) const {
    const double lower =
        edgeAttached_ ? -std::numeric_limits<double>::infinity() : activeDetents_.front().offset;
    const double clamped = std::clamp(offset, lower, activeDetents_.back().offset);
    return std::max(0.0, roundToScale(fullFrame_.size.height - (clamped - fullFrame_.origin.y)));
}

ipr::Rect SheetLayout::untransformedFrame() const {
    return {
        fullFrame_.origin.x,
        roundToScale(currentOffset_),
        fullFrame_.size.width,
        heightAtOffset(currentOffset_)
    };
}

ipr::Rect SheetLayout::frameOfPresentedViewInContainerView() const {
    const double offset = input_.presented ? offsetForCurrentActiveDetent() : dismissOffset_;
    return {fullFrame_.origin.x, roundToScale(offset), fullFrame_.size.width, heightAtOffset(offset)};
}

double SheetLayout::percentPresented() const {
    return clamp01(unlerp(currentOffset_, dismissOffset_, activeDetents_.back().offset));
}

std::pair<double, double> SheetLayout::percentFullHeight() const {
    const double stackTop = stackFrame_.origin.y;
    if (std::round(activeDetents_.front().offset) > std::round(stackTop) && !functionallyFullScreen_) {
        return {0, 0};
    }
    const double next = activeDetents_.size() >= 2 ? activeDetents_[1].offset : dismissOffset_;
    const double p0 = clamp01(unlerp(currentOffset_, next, stackTop));
    double p1 = 1;
    if (activeDetents_.size() >= 2) {
        if (std::round(activeDetents_[1].offset) == std::round(stackTop)) {
            p1 = currentOffset_ <= stackTop ? 1 : 0;
        } else {
            p1 = clamp01(unlerp(currentOffset_, activeDetents_[1].offset, stackTop));
        }
    }
    return {p0, p1};
}

SheetLayout::Bracket SheetLayout::bracket(double offset) const {
    std::vector<double> offsets;
    for (const auto &detent : activeDetents_) {
        offsets.push_back(detent.offset);
    }
    if (input_.dismissible) {
        offsets.push_back(dismissOffset_);
    }
    if (offsets.size() == 1) {
        return {offsets.front(), offsets.front(), 0};
    }
    const double y = std::clamp(offset, offsets.front(), offsets.back());
    for (size_t i = 0; i + 1 < offsets.size(); ++i) {
        if (y <= offsets[i + 1]) {
            return {offsets[i], offsets[i + 1], clamp01(unlerp(y, offsets[i], offsets[i + 1]))};
        }
    }
    return {offsets.back(), offsets.back(), 0};
}

double SheetLayout::percentCapsular() const {
    const auto b = bracket(currentOffset_);
    const auto capsule = [&](double offset) {
        return heightAtOffset(offset) <= capsuleHeightThreshold ? 1.0 : 0.0;
    };
    return lerp(b.fraction, capsule(b.from), capsule(b.to));
}

double SheetLayout::percentMaximum() const {
    const auto b = bracket(currentOffset_);
    const auto maximum = [&](double offset) {
        return heightAtOffset(offset) >= fullFrame_.size.height ? 1.0 : 0.0;
    };
    return lerp(b.fraction, maximum(b.from), maximum(b.to));
}

double SheetLayout::percentDimmed() const {
    if (!dimmingIndex_) {
        return 0;
    }
    const size_t i = *dimmingIndex_;
    const double next = i + 1 < activeDetents_.size() ? activeDetents_[i + 1].offset : dismissOffset_;
    return clamp01(unlerp(currentOffset_, next, activeDetents_[i].offset));
}

SheetLayout::InsetTransform SheetLayout::insetTransform() const {
    InsetTransform transform;
    if (!effectiveFloatingChrome_ || !edgeAttached_ || fullFrame_.size.width <= 0) {
        return transform;
    }
    const auto &bounds = input_.containerBounds;
    const double left = fullFrame_.origin.x - bounds.origin.x;
    const double right = bounds.origin.x + bounds.size.width - (fullFrame_.origin.x + fullFrame_.size.width);
    const double bottom =
        bounds.origin.y + bounds.size.height - (fullFrame_.origin.y + fullFrame_.size.height);
    const double side = std::min(left, right);
    const double capsuleSide = std::max(0.0, capsuleSheetInset - side);
    const double mediumSide = std::max(0.0, mediumSheetInset - side);
    const double capsuleBottom = std::max(0.0, capsuleSheetInset - bottom);
    const double mediumBottom = std::max(0.0, mediumSheetInset - bottom);
    const double pf = 1 - percentFullHeight().second;
    const double pc = percentCapsular();
    const double halfWidth = fullFrame_.size.width / 2;
    const double fraction = lerp(pc, lerp(pf, 0, mediumSide / halfWidth), capsuleSide / halfWidth);
    const double bottomOffset = lerp(pc, lerp(pf, 0, mediumBottom), capsuleBottom);
    const auto frame = untransformedFrame();
    transform.scale = clamp01(1 - fraction);
    const double hw = fraction * frame.size.width / 2;
    const double hh = fraction * frame.size.height / 2;
    transform.translationY = input_.presented ? -(hw - hh + std::max(0.0, bottomOffset - hw)) : 0;
    transform.sideGap = hw;
    transform.bottomGap = std::max(hw, bottomOffset);
    return transform;
}

double SheetLayout::transformScale() const {
    return insetTransform().scale;
}

double SheetLayout::transformTranslationY() const {
    return insetTransform().translationY;
}

ipr::CornerRadii SheetLayout::cornerRadiiAtOffset(double offset, double maximum) const {
    const double height = heightAtOffset(offset);
    if (height <= capsuleHeightThreshold) {
        return {height / 2, height / 2, height / 2, height / 2};
    }
    // The container's concentric radius at each corner: the display radius less the sheet's inset from that
    // corner (its full-height frame in the container, grown by the inset transform's gaps).
    const auto &bounds = input_.containerBounds;
    const auto gaps = insetTransform();
    const double left = fullFrame_.origin.x - bounds.origin.x + gaps.sideGap;
    const double right =
        bounds.origin.x + bounds.size.width - (fullFrame_.origin.x + fullFrame_.size.width) + gaps.sideGap;
    const double top = fullFrame_.origin.y - bounds.origin.y;
    const double bottom = bounds.origin.y + bounds.size.height -
                          (fullFrame_.origin.y + fullFrame_.size.height) + gaps.bottomGap;
    const double r = input_.displayCornerRadius;
    const auto concentric = [&](double horizontal, double vertical) {
        return std::max(0.0, r - std::max(horizontal, vertical));
    };
    double topLeft = concentric(left, top);
    double topRight = concentric(right, top);
    double bottomLeft = concentric(left, bottom);
    double bottomRight = concentric(right, bottom);
    if (!edgeAttached_) {
        topLeft = topRight = std::max(topLeft, topRight);
        bottomLeft = bottomRight = std::max(bottomLeft, bottomRight);
    }
    const double minimumTop = edgeAttached_ ? minimumEdgeAttachedTop : minimumFloating;
    const double minimumBottom = edgeAttached_ ? minimumEdgeAttachedBottom : minimumFloating;
    return {
        lerp(maximum, minimumTop, std::max(minimumTop, topLeft)),
        std::max(minimumBottom, bottomLeft),
        std::max(minimumBottom, bottomRight),
        lerp(maximum, minimumTop, std::max(minimumTop, topRight)),
    };
}

ipr::CornerRadii SheetLayout::cornerRadii() const {
    if (input_.preferredCornerRadius) {
        const double r = *input_.preferredCornerRadius;
        return {r, r, r, r};
    }
    if (!effectiveFloatingChrome_) {
        // Without floating chrome every corner uses the metrics' radius; a full-screen sheet has none.
        const double r = functionallyFullScreen_ ? 0 : metricsCornerRadius;
        return {r, r, r, r};
    }
    const auto b = bracket(currentOffset_);
    const double maximum = percentMaximum();
    const auto from = cornerRadiiAtOffset(b.from, maximum);
    const auto to = cornerRadiiAtOffset(b.to, maximum);
    ipr::CornerRadii radii{
        lerp(b.fraction, from.topLeft, to.topLeft),
        lerp(b.fraction, from.bottomLeft, to.bottomLeft),
        lerp(b.fraction, from.bottomRight, to.bottomRight),
        lerp(b.fraction, from.topRight, to.topRight),
    };
    // Post-processing at depth 0: a full-width edge-attached sheet's bottom corners approach the display's
    // as its bottom inset goes from 8 points to none.
    const auto &bounds = input_.containerBounds;
    if (edgeAttached_ && fullFrame_.size.width == bounds.size.width) {
        const double factor = 1 - clamp01(insetTransform().bottomGap / mediumSheetInset);
        radii.bottomLeft = lerp(factor, radii.bottomLeft, input_.displayCornerRadius);
        radii.bottomRight = lerp(factor, radii.bottomRight, input_.displayCornerRadius);
    }
    return radii;
}

bool SheetLayout::usesLargeBackground() const {
    return percentFullHeight().second > 0.5 && (percentDimmed() > 0 || edgeAttached_);
}

double SheetLayout::grabberAlpha() const {
    return input_.wantsGrabber ? 1 : 0;
}

ipr::Size SheetLayout::grabberSize() const {
    if (!input_.wantsGrabber) {
        return {0, 0};
    }
    return input_.floatingChrome ? ipr::Size{60, 4} : ipr::Size{36, 5};
}

bool SheetLayout::dimmingIgnoresTouches(bool dragging) const {
    if (!edgeAttached_) {
        return dragging;
    }
    if (currentOffset_ > containerMargins().top + additionalMargins(true).top) {
        return dragging;
    }
    if (fullFrame_.size.width != input_.containerBounds.size.width) {
        return dragging;
    }
    return true;
}

double SheetLayout::rubberBandExtentBeyondMinimumOffset() const {
    return std::clamp(
        input_.containerBounds.origin.y + activeDetents_.front().offset - input_.safeArea.top, 0.0, 100.0
    );
}

double SheetLayout::rubberBandExtentBeyondMaximumOffset() const {
    return std::clamp(0.25 * fullFrame_.size.height, 0.0, 200.0);
}
} // namespace uiui::detail::sheet
