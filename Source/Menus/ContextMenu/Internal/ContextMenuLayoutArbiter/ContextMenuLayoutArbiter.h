//
//  Created by ktiays on 2026/12/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"
#include "UiUi/Views/View/EdgeInsets.h"
#include <functional>

namespace uiui::detail::contextMenu {

enum class MenuAlignment;

// Attachment edge of the menu relative to the preview platter (matches UIRectEdge).
enum class MenuAttachmentEdge : unsigned {
    Top = 1,
    Left = 2,
    Bottom = 4,
    Right = 8,
};

struct ContextMenuLayoutInput {
    ipr::Size containerSize;
    EdgeInsets safeAreaInsets;
    bool regularHorizontalSizeClass = false;
    bool rightToLeft = false;
    bool isCompact = false;
    bool hasPreview = false;
    bool hasCustomPreview = false;
    ipr::Point attachmentPoint;
    ipr::Rect sourcePreviewRect;
    ipr::Size customPreviewPreferredSize;
    double menuWidth = 250.0;
    double menuPreferredHeight = 0.0;
};

struct ContextMenuLayoutResult {
    ipr::Rect contentBounds;
    ipr::Rect previewFrame;
    ipr::Size previewBoundsSize;
    double previewScale = 1.0;
    ipr::Rect menuFrame;
    ipr::Point menuAnchorPoint{0.5, 0.0};
    MenuAttachmentEdge attachmentEdge = MenuAttachmentEdge::Bottom;
    bool alignedLeading = true;
    bool alignedCenter = false;
    bool hangsDown = true;
};

// _UIContextMenuLayoutArbiter: computes preview platter bounds/scale, menu attachment edge, alignment,
// union-constrained positioning, and menu anchor point for rich (preview + menu) and compact (point
// attached) context menu presentations.
class ContextMenuLayoutArbiter final {
    public:
    static constexpr double minimumContainerInset = 8.0;
    static constexpr double richContentSpacing = 16.0;
    static constexpr double maxLiftScale = 1.15;
    static constexpr double maxLiftScaleUpPoints = 26.0;
    static constexpr double customPreviewMaxWidth = 343.0;
    static constexpr double customPreviewMaxHeight = 490.0;
    static constexpr double customPreviewReservedHeight = 198.0;
    static constexpr double maxMenuHeightCap = 520.0;

    static ContextMenuLayoutResult computeLayout(const ContextMenuLayoutInput &input);
};

} // namespace uiui::detail::contextMenu
