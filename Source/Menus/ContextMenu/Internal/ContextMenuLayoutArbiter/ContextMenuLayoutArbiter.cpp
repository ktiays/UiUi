//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Menus/ContextMenu/Internal/ContextMenuLayoutArbiter/ContextMenuLayoutArbiter.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::contextMenu {
namespace {

ipr::Point rectCenter(ipr::Rect rect) {
    return {rect.origin.x + rect.size.width / 2, rect.origin.y + rect.size.height / 2};
}

ipr::Rect unionRect(ipr::Rect a, ipr::Rect b) {
    const double minX = std::min(a.origin.x, b.origin.x);
    const double minY = std::min(a.origin.y, b.origin.y);
    const double maxX = std::max(a.origin.x + a.size.width, b.origin.x + b.size.width);
    const double maxY = std::max(a.origin.y + a.size.height, b.origin.y + b.size.height);
    return {minX, minY, std::max(0.0, maxX - minX), std::max(0.0, maxY - minY)};
}

ipr::Rect constrainRectWithin(ipr::Rect rect, ipr::Rect bounds) {
    const double maxX = std::max(bounds.origin.x, bounds.origin.x + bounds.size.width - rect.size.width);
    const double maxY = std::max(bounds.origin.y, bounds.origin.y + bounds.size.height - rect.size.height);
    rect.origin.x = std::clamp(rect.origin.x, bounds.origin.x, maxX);
    rect.origin.y = std::clamp(rect.origin.y, bounds.origin.y, maxY);
    return rect;
}

double horizontalRichMargin(ipr::Size containerSize, EdgeInsets safe) {
    if (containerSize.width < 320.0) {
        return ContextMenuLayoutArbiter::minimumContainerInset;
    }
    const double usableWidth = containerSize.width - safe.left - safe.right;
    return (usableWidth <= 402.0 || (safe.left > 0 && safe.right > 0)) ? 16.0 : 20.0;
}

} // namespace

ContextMenuLayoutResult ContextMenuLayoutArbiter::computeLayout(const ContextMenuLayoutInput &input) {
    ContextMenuLayoutResult result;
    const auto size = input.containerSize;
    const auto safe = input.safeAreaInsets;

    const double top = std::max(minimumContainerInset, safe.top);
    const double bottom = std::max(minimumContainerInset, safe.bottom);
    const double horizontalBase = input.isCompact ? minimumContainerInset : horizontalRichMargin(size, safe);
    const double left = std::max(horizontalBase, safe.left);
    const double right = std::max(horizontalBase, safe.right);

    const ipr::Rect content{
        left, top, std::max(0.0, size.width - left - right), std::max(0.0, size.height - top - bottom)
    };
    result.contentBounds = content;

    const double menuWidth = std::min(input.menuWidth, content.size.width);

    if (input.isCompact) {
        const double menuHeight = std::min(input.menuPreferredHeight, content.size.height);
        const auto point = input.attachmentPoint;
        double x = input.rightToLeft ? point.x - 2.0 - menuWidth : point.x + 2.0;
        double y = point.y;
        const ipr::Rect menuRect = constrainRectWithin({x, y, menuWidth, menuHeight}, content);
        const double anchorX = menuWidth > 0 ? std::clamp((point.x - menuRect.origin.x) / menuWidth, 0.0, 1.0)
                                             : (input.rightToLeft ? 1.0 : 0.0);
        const double anchorY =
            menuHeight > 0 ? std::clamp((point.y - menuRect.origin.y) / menuHeight, 0.0, 1.0) : 0.0;
        result.menuFrame = menuRect;
        result.menuAnchorPoint = {anchorX, anchorY};
        result.attachmentEdge = anchorY <= 0.5 ? MenuAttachmentEdge::Bottom : MenuAttachmentEdge::Top;
        result.alignedLeading = true;
        result.alignedCenter = false;
        result.hangsDown = anchorY <= 0.5;
        return result;
    }

    // Rich presentation without a preview source (e.g. collection background long-press).
    if (!input.hasPreview || input.sourcePreviewRect.size.width <= 0 ||
        input.sourcePreviewRect.size.height <= 0) {
        const double menuHeight =
            std::min({input.menuPreferredHeight, content.size.height, maxMenuHeightCap});
        const auto point = input.attachmentPoint;
        const double aboveSpace = point.y - content.origin.y;
        const double belowSpace = content.origin.y + content.size.height - point.y;
        const bool hangsDown = belowSpace >= aboveSpace;
        const double x = point.x - menuWidth / 2;
        const double y = hangsDown ? point.y + richContentSpacing : point.y - richContentSpacing - menuHeight;
        result.previewFrame = {point.x, point.y, 0, 0};
        result.previewBoundsSize = {0, 0};
        result.previewScale = 1.0;
        result.menuFrame = constrainRectWithin({x, y, menuWidth, menuHeight}, content);
        result.menuAnchorPoint = {0.5, hangsDown ? 0.0 : 1.0};
        result.attachmentEdge = hangsDown ? MenuAttachmentEdge::Bottom : MenuAttachmentEdge::Top;
        result.alignedCenter = true;
        result.alignedLeading = false;
        result.hangsDown = hangsDown;
        return result;
    }

    // Rich presentation with preview (layout 0 with custom previewProvider, layout 1 with source view).
    const auto sourceRect = input.sourcePreviewRect;
    const auto sourceCenter = rectCenter(sourceRect);
    const double contentMidX = rectCenter(content).x;

    double previewWidth = 0;
    double previewHeight = 0;
    double previewScale = 1.0;
    ipr::Size previewBoundsSize = sourceRect.size;

    if (input.hasCustomPreview) {
        ipr::Size preferred = input.customPreviewPreferredSize;
        if (preferred.width <= 0 || preferred.height <= 0) {
            preferred = {
                std::min(content.size.width, customPreviewMaxWidth),
                std::min(content.size.height * 0.6, customPreviewMaxHeight)
            };
        }
        previewWidth = std::min({preferred.width, content.size.width, customPreviewMaxWidth});
        previewHeight = std::min({preferred.height, content.size.height * 0.75, customPreviewMaxHeight});
        previewBoundsSize = {previewWidth, previewHeight};
        previewScale = 1.0;
    } else {
        const double sourceW = std::max(1.0, sourceRect.size.width);
        const double sourceH = std::max(1.0, sourceRect.size.height);
        const double maxEdge = std::max(sourceW, sourceH);
        const double scaleByWidth = content.size.width / sourceW;
        const double scaleByLift = std::min(maxLiftScale, (maxEdge + maxLiftScaleUpPoints) / maxEdge);
        previewScale = std::min(scaleByWidth, scaleByLift);
        if (sourceH * previewScale > content.size.height) {
            previewScale = std::min(previewScale, content.size.height / sourceH);
        }
        previewScale = std::max(0.01, previewScale);
        previewWidth = sourceW * previewScale;
        previewHeight = sourceH * previewScale;
        previewBoundsSize = {sourceW, sourceH};
    }

    // Attachment edge selection (_defaultAttachmentEdge).
    const double aboveSpace = sourceCenter.y - content.origin.y;
    const double belowSpace = content.origin.y + content.size.height - sourceCenter.y;
    const double availableAbove = aboveSpace - (richContentSpacing + previewHeight * 0.5);
    const double availableBelow = belowSpace - (richContentSpacing + previewHeight * 0.5);

    MenuAttachmentEdge edge = aboveSpace > belowSpace ? MenuAttachmentEdge::Top : MenuAttachmentEdge::Bottom;
    if (input.regularHorizontalSizeClass && availableAbove < input.menuPreferredHeight &&
        availableBelow < input.menuPreferredHeight &&
        content.size.width >= menuWidth + richContentSpacing + 120.0) {
        edge = sourceCenter.x <= contentMidX ? MenuAttachmentEdge::Right : MenuAttachmentEdge::Left;
    }

    const bool isHorizontal = (edge == MenuAttachmentEdge::Left || edge == MenuAttachmentEdge::Right);

    // Menu height budget (_computedMenuBoundsForContentBounds) and final preview fit.
    double menuHeight = 0;
    if (isHorizontal) {
        const double maxMenuH = std::min(content.size.height, maxMenuHeightCap);
        menuHeight = std::min(input.menuPreferredHeight, maxMenuH);
        const double maxPreviewW = std::max(1.0, content.size.width - richContentSpacing - menuWidth);
        if (input.hasCustomPreview) {
            previewWidth = std::min(previewWidth, maxPreviewW);
            previewHeight = std::min(previewHeight, content.size.height);
            previewBoundsSize = {previewWidth, previewHeight};
        } else {
            if (previewWidth > maxPreviewW) {
                previewScale = std::min(previewScale, maxPreviewW / previewBoundsSize.width);
            }
            if (previewHeight > content.size.height) {
                previewScale = std::min(previewScale, content.size.height / previewBoundsSize.height);
            }
            previewScale = std::max(0.01, previewScale);
            previewWidth = previewBoundsSize.width * previewScale;
            previewHeight = previewBoundsSize.height * previewScale;
        }
    } else {
        const double reservedPreview =
            input.hasCustomPreview ? std::min(previewHeight, customPreviewReservedHeight)
                                   : std::min(previewHeight + richContentSpacing, content.size.height * 0.55);
        const double maxMenuH =
            std::min(std::max(0.0, content.size.height - reservedPreview), maxMenuHeightCap);
        menuHeight = std::min(input.menuPreferredHeight, maxMenuH);
        if (previewHeight + richContentSpacing + menuHeight > content.size.height) {
            const double availablePreviewH =
                std::max(1.0, content.size.height - richContentSpacing - menuHeight);
            if (input.hasCustomPreview) {
                previewHeight = std::min(previewHeight, availablePreviewH);
                previewBoundsSize.height = previewHeight;
            } else {
                previewScale =
                    std::max(0.01, std::min(previewScale, availablePreviewH / previewBoundsSize.height));
                previewWidth = previewBoundsSize.width * previewScale;
                previewHeight = previewBoundsSize.height * previewScale;
            }
        }
    }

    // Automatic alignment for vertical attachment.
    bool alignCenter = false;
    bool alignLeft = true;
    if (!isHorizontal) {
        if (sourceRect.size.width < size.width && std::abs(sourceCenter.x - contentMidX) <= 1.0) {
            alignCenter = true;
            alignLeft = false;
        } else {
            alignLeft = sourceCenter.x <= contentMidX;
        }
    }

    auto computeMenuRectForPreview = [&](ipr::Rect preview) -> ipr::Rect {
        if (edge == MenuAttachmentEdge::Right) {
            return {
                preview.origin.x + preview.size.width + richContentSpacing,
                preview.origin.y,
                menuWidth,
                menuHeight
            };
        }
        if (edge == MenuAttachmentEdge::Left) {
            return {
                preview.origin.x - richContentSpacing - menuWidth, preview.origin.y, menuWidth, menuHeight
            };
        }
        double menuX = preview.origin.x;
        if (alignCenter) {
            menuX = preview.origin.x + (preview.size.width - menuWidth) / 2;
        } else if (!alignLeft) {
            menuX = preview.origin.x + preview.size.width - menuWidth;
        }
        const double menuY = edge == MenuAttachmentEdge::Bottom
                                 ? preview.origin.y + preview.size.height + richContentSpacing
                                 : preview.origin.y - richContentSpacing - menuHeight;
        return {menuX, menuY, menuWidth, menuHeight};
    };

    // Union-constrained positioning (_positionPlatterFrame:andActionViewFrame:inBounds:aboutSourcePoint:).
    const ipr::Rect tentativePreview{
        sourceCenter.x - previewWidth / 2, sourceCenter.y - previewHeight / 2, previewWidth, previewHeight
    };
    const ipr::Rect tentativeMenu = computeMenuRectForPreview(tentativePreview);
    const ipr::Rect combined = unionRect(tentativePreview, tentativeMenu);
    const ipr::Rect constrainedCombined = constrainRectWithin(combined, content);
    const double shiftX = constrainedCombined.origin.x - combined.origin.x;
    const double shiftY = constrainedCombined.origin.y - combined.origin.y;

    const ipr::Rect previewFrame = constrainRectWithin(
        {tentativePreview.origin.x + shiftX, tentativePreview.origin.y + shiftY, previewWidth, previewHeight},
        content
    );
    const ipr::Rect menuFrame = constrainRectWithin(computeMenuRectForPreview(previewFrame), content);

    // Menu anchor point (_computedMenuAnchorPointForMenuFrame:previewFrame:).
    double anchorX = 0.5;
    double anchorY = 0.0;
    if (isHorizontal) {
        anchorX = edge == MenuAttachmentEdge::Left ? 1.0 : 0.0;
        anchorY = 0.0;
    } else {
        const bool menuWider = menuFrame.size.width > previewFrame.size.width;
        if (alignCenter) {
            anchorX = 0.5;
        } else if (alignLeft) {
            anchorX = menuWider ? 0.1 : 0.0;
        } else {
            anchorX = menuWider ? 0.9 : 1.0;
        }
        anchorY = edge == MenuAttachmentEdge::Top ? 1.0 : 0.0;
    }

    result.previewFrame = previewFrame;
    result.previewBoundsSize = previewBoundsSize;
    result.previewScale = previewScale;
    result.menuFrame = menuFrame;
    result.menuAnchorPoint = {anchorX, anchorY};
    result.attachmentEdge = edge;
    result.alignedCenter = alignCenter;
    result.alignedLeading = input.rightToLeft ? !alignLeft : alignLeft;
    result.hangsDown = edge != MenuAttachmentEdge::Top;
    return result;
}

} // namespace uiui::detail::contextMenu
