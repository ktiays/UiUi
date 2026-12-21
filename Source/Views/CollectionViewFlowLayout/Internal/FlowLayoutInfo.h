//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Views/View/EdgeInsets.h"
#include "Scene/Layer.h"
#include <optional>
#include <vector>

namespace uiui::detail::flowLayout {

// Horizontal alignment of a line: 0 leading, 1 center, 2 trailing, 3 justified. UIKit's defaults are
// justified lines and a leading last line.
enum class RowAlignment { Leading = 0, Center = 1, Trailing = 2, Justified = 3 };

class FlowLayoutInfo;
class FlowLayoutSection;

struct FlowLayoutItem {
    ipr::Size size;
    // Relative to the item's line after FlowLayoutRow::layoutRow.
    ipr::Rect frame;
};

struct FlowLayoutRow {
    std::vector<size_t> items;
    bool complete = false;
    // All items share one extent along the line (estimated sizes only).
    bool fixedItemSize = false;
    ipr::Size rowSize;
    // Relative to the section.
    ipr::Rect rowFrame;

    void layoutRow(FlowLayoutSection &section, const FlowLayoutInfo &info);
};

// Its metrics, and either uniform grid arithmetic or items broken into lines. Frames are relative to the
// section.
class FlowLayoutSection {
    public:
    size_t itemsCount = 0;
    // Every item has `itemSize`; frames come from grid arithmetic and no item objects exist.
    bool fixedItemSize = true;
    ipr::Size itemSize;
    std::vector<FlowLayoutItem> items;
    std::vector<FlowLayoutRow> rows;
    std::vector<size_t> rowOfItem;
    double lineSpacing = 10;
    double interItemSpacing = 10;
    double headerDimension = 0;
    double footerDimension = 0;
    EdgeInsets margins;
    RowAlignment commonAlignment = RowAlignment::Justified;
    RowAlignment lastAlignment = RowAlignment::Leading;

    // Uniform grid values.
    double otherMargin = 0;
    double beginMargin = 0;
    double endMargin = 0;
    double actualGap = 0;
    double lastRowBeginMargin = 0;
    double lastRowEndMargin = 0;
    double lastRowActualGap = 0;
    size_t itemsByRowCount = 0;
    std::optional<size_t> indexOfIncompleteRow;
    bool lastRowIncomplete = false;

    ipr::Rect frame;
    ipr::Rect headerFrame;
    ipr::Rect footerFrame;

    void computeLayout(const FlowLayoutInfo &info, bool estimating);

    // The item's frame relative to the section, unrounded.
    ipr::Rect frameForItem(size_t item, const FlowLayoutInfo &info) const;

    private:
    void computeUniformLayout(const FlowLayoutInfo &info);

    void computeRowLayout(const FlowLayoutInfo &info, bool estimating);
};

class FlowLayoutInfo {
    public:
    bool horizontal = false;
    // The collection view's extent across the scroll direction, less the content inset.
    double dimension = 0;
    std::vector<FlowLayoutSection> sections;
    ipr::Size contentSize;
};

} // namespace uiui::detail::flowLayout
