//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewFlowLayout/Internal/FlowLayoutInfo.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::flowLayout {
namespace {

double along(const ipr::Size &size, bool horizontal) {
    return horizontal ? size.height : size.width;
}

double across(const ipr::Size &size, bool horizontal) {
    return horizontal ? size.width : size.height;
}

} // namespace

void FlowLayoutRow::layoutRow(FlowLayoutSection &section, const FlowLayoutInfo &info) {
    const bool horizontal = info.horizontal;
    const double length = info.dimension;
    double gap = horizontal ? section.lineSpacing : section.interItemSpacing;
    const auto &margins = section.margins;
    const double begin = horizontal ? margins.top : margins.left;
    const double end = horizontal ? margins.bottom : margins.right;
    double sum = 0;
    double maximumCross = 0;
    for (const auto index : items) {
        sum += along(section.items[index].size, horizontal);
        maximumCross = std::max(maximumCross, across(section.items[index].size, horizontal));
    }
    rowSize = horizontal ? ipr::Size{maximumCross, length} : ipr::Size{length, maximumCross};
    const double count = static_cast<double>(items.size());
    const auto alignment = complete ? section.commonAlignment : section.lastAlignment;
    double start = begin;
    switch (alignment) {
        case RowAlignment::Center:
            start = begin + (length - sum - gap * (count - 1) - end - begin) / 2;
            break;
        case RowAlignment::Trailing:
            start = length - sum - gap * (count - 1) - end;
            break;
        case RowAlignment::Justified:
            if (items.size() <= 1) {
                const double space = length - (end + begin);
                start = space >= sum ? begin + (space - sum) / 2 : begin;
                gap = 0;
            } else {
                gap = (length - sum - begin - end) / (count - 1);
                start = begin;
            }
            break;
        case RowAlignment::Leading:
            break;
    }
    if (!complete && fixedItemSize && !items.empty() && section.commonAlignment == RowAlignment::Justified &&
        (section.lastAlignment == RowAlignment::Leading || section.lastAlignment == RowAlignment::Trailing)) {
        const double itemAlong = along(section.items[items.back()].size, horizontal);
        const double spacing = horizontal ? section.lineSpacing : section.interItemSpacing;
        const double space = length - begin - end;
        const double fitting = std::max(1.0, std::floor((space + spacing) / (itemAlong + spacing)));
        gap = fitting >= 2 ? (length - itemAlong * fitting - begin - end) / (fitting - 1) : 0;
        start = begin;
    }
    for (const auto index : items) {
        auto &item = section.items[index];
        const double crossOffset = (maximumCross - across(item.size, horizontal)) / 2;
        if (horizontal) {
            item.frame = {crossOffset, start, item.size.width, item.size.height};
        } else {
            item.frame = {start, crossOffset, item.size.width, item.size.height};
        }
        start += gap + along(item.size, horizontal);
    }
}

void FlowLayoutSection::computeLayout(const FlowLayoutInfo &info, bool estimating) {
    const double length = info.dimension;
    const bool vertical = !info.horizontal;
    headerFrame = headerDimension > 0 ? (vertical ? ipr::Rect{0, 0, length, headerDimension}
                                                  : ipr::Rect{0, 0, headerDimension, length})
                                      : ipr::Rect{};
    if (fixedItemSize && !estimating) {
        computeUniformLayout(info);
    } else {
        computeRowLayout(info, estimating);
    }
}

void FlowLayoutSection::computeUniformLayout(const FlowLayoutInfo &info) {
    const double length = info.dimension;
    const bool vertical = !info.horizontal;
    const double itemAlong = vertical ? itemSize.width : itemSize.height;
    const double itemCross = vertical ? itemSize.height : itemSize.width;
    const double begin = vertical ? margins.left : margins.top;
    const double end = vertical ? margins.right : margins.bottom;
    const double ii = interItemSpacing;
    otherMargin = headerDimension + (vertical ? margins.top : margins.left);
    double crossEnd = otherMargin;
    indexOfIncompleteRow.reset();
    lastRowIncomplete = false;
    if (itemsCount > 0) {
        const double available = length - (begin + end);
        const size_t perRow =
            static_cast<size_t>(std::max(1.0, std::floor((ii + available) / (ii + itemAlong))));
        size_t rowsCount = itemsCount / perRow;
        const size_t remainder = itemsCount % perRow;
        itemsByRowCount = perRow;
        lastRowIncomplete = remainder != 0;
        if (remainder != 0) {
            indexOfIncompleteRow = rowsCount;
            ++rowsCount;
        }
        const auto used = [&](double count) { return (ii + itemAlong) * count - ii; };
        const double perRowCount = static_cast<double>(perRow);
        switch (commonAlignment) {
            case RowAlignment::Center:
                actualGap = ii;
                beginMargin = begin + (length - (end + begin + used(perRowCount))) / 2;
                endMargin = beginMargin;
                break;
            case RowAlignment::Leading:
                actualGap = ii;
                beginMargin = begin;
                endMargin = length - begin - used(perRowCount);
                break;
            case RowAlignment::Trailing:
                actualGap = ii;
                beginMargin = length - end - used(perRowCount);
                endMargin = end;
                break;
            case RowAlignment::Justified:
                if (perRow <= 1) {
                    actualGap = ii;
                    beginMargin = begin + (length - itemAlong - begin - end) / 2;
                    endMargin = end + (length - itemAlong - begin - end) / 2;
                } else {
                    actualGap = (length - begin - end - itemAlong * perRowCount) / (perRowCount - 1);
                    beginMargin = begin;
                    endMargin = end;
                }
                break;
        }
        if (remainder != 0) {
            const double remainderCount = static_cast<double>(remainder);
            switch (lastAlignment) {
                case RowAlignment::Center:
                    lastRowActualGap = ii;
                    lastRowBeginMargin = begin + (length - (end + begin + used(remainderCount))) / 2;
                    break;
                case RowAlignment::Trailing:
                    lastRowActualGap = ii;
                    lastRowBeginMargin = length - end - used(remainderCount);
                    break;
                case RowAlignment::Justified:
                    if (remainder <= 1) {
                        lastRowActualGap = ii;
                        lastRowBeginMargin = begin + (length - itemAlong - begin - end) / 2;
                    } else {
                        lastRowActualGap =
                            (length - used(remainderCount) - begin - end) / (remainderCount - 1);
                        lastRowBeginMargin = begin;
                    }
                    break;
                case RowAlignment::Leading:
                    lastRowActualGap = ii;
                    lastRowBeginMargin = begin;
                    break;
            }
        }
        crossEnd = otherMargin + (lineSpacing + itemCross) * static_cast<double>(rowsCount) - lineSpacing;
    }
    crossEnd += vertical ? margins.bottom : margins.right;
    footerFrame = footerDimension > 0 ? (vertical ? ipr::Rect{0, crossEnd, length, footerDimension}
                                                  : ipr::Rect{crossEnd, 0, footerDimension, length})
                                      : ipr::Rect{};
    crossEnd += footerDimension;
    frame = vertical ? ipr::Rect{0, 0, length, crossEnd} : ipr::Rect{0, 0, crossEnd, length};
}

void FlowLayoutSection::computeRowLayout(const FlowLayoutInfo &info, bool estimating) {
    // Greedy line breaking. With individual sizes, horizontal scrolling packs a column with the line
    // spacing and separates columns with the interitem spacing; the estimated path packs with the
    // interitem spacing.
    const double length = info.dimension;
    const bool vertical = !info.horizontal;
    const double available =
        length - (vertical ? margins.left + margins.right : margins.top + margins.bottom);
    const double gapInside = vertical || estimating ? interItemSpacing : lineSpacing;
    const double gapBetween = vertical ? lineSpacing : estimating ? lineSpacing : interItemSpacing;
    const double crossStart = headerDimension + (vertical ? margins.top : margins.left);
    rows.clear();
    if (items.empty()) {
        double crossEnd = crossStart + (vertical ? margins.bottom : margins.right);
        footerFrame = footerDimension > 0 ? (vertical ? ipr::Rect{0, crossEnd, length, footerDimension}
                                                      : ipr::Rect{crossEnd, 0, footerDimension, length})
                                          : ipr::Rect{};
        crossEnd += footerDimension;
        frame = vertical ? ipr::Rect{0, 0, length, crossEnd} : ipr::Rect{0, 0, crossEnd, length};
        return;
    }
    const auto sameAlong = [&](const FlowLayoutRow &row) {
        if (row.items.empty()) {
            return false;
        }
        const double first = along(items[row.items.front()].size, info.horizontal);
        return std::all_of(row.items.begin(), row.items.end(), [&](size_t index) {
            return along(items[index].size, info.horizontal) == first;
        });
    };
    double remaining = available;
    double previousRemaining = available;
    bool allSingle = true;
    bool hasRow = false;
    for (size_t index = 0; index < items.size(); ++index) {
        const double itemAlong = along(items[index].size, info.horizontal);
        if (!hasRow) {
            rows.emplace_back();
            hasRow = true;
        }
        if (itemAlong > remaining) {
            // The item does not fit: close the line. An oversized first item leaves an empty leading line.
            auto &row = rows.back();
            row.complete = true;
            if (allSingle) {
                allSingle = row.items.size() == 1;
            }
            row.fixedItemSize = estimating && sameAlong(row);
            row.layoutRow(*this, info);
            rows.emplace_back();
            rows.back().items.push_back(index);
            previousRemaining = remaining;
            remaining = available - (gapInside + itemAlong);
        } else {
            rows.back().items.push_back(index);
            remaining -= gapInside + itemAlong;
        }
    }
    auto &last = rows.back();
    last.fixedItemSize = estimating && sameAlong(last);
    if ((allSingle && last.items.size() == 1) || (remaining == previousRemaining && rows.size() >= 2)) {
        last.complete = true;
    }
    last.layoutRow(*this, info);
    double cross = crossStart;
    rowOfItem.assign(items.size(), 0);
    for (size_t rowIndex = 0; rowIndex < rows.size(); ++rowIndex) {
        auto &row = rows[rowIndex];
        row.rowFrame = vertical ? ipr::Rect{0, cross, row.rowSize.width, row.rowSize.height}
                                : ipr::Rect{cross, 0, row.rowSize.width, row.rowSize.height};
        cross += gapBetween + (vertical ? row.rowSize.height : row.rowSize.width);
        for (const auto index : row.items) {
            rowOfItem[index] = rowIndex;
        }
    }
    double crossEnd = cross - gapBetween + (vertical ? margins.bottom : margins.right);
    footerFrame = footerDimension > 0 ? (vertical ? ipr::Rect{0, crossEnd, length, footerDimension}
                                                  : ipr::Rect{crossEnd, 0, footerDimension, length})
                                      : ipr::Rect{};
    crossEnd += footerDimension;
    frame = vertical ? ipr::Rect{0, 0, length, crossEnd} : ipr::Rect{0, 0, crossEnd, length};
}

ipr::Rect FlowLayoutSection::frameForItem(size_t item, const FlowLayoutInfo &info) const {
    const bool vertical = !info.horizontal;
    if (fixedItemSize && rows.empty()) {
        // The full lines' begin and gap place an incomplete last line in the grid columns unless the lines
        // are not justified.
        const size_t perRow = std::max<size_t>(1, itemsByRowCount);
        const size_t row = item / perRow;
        const size_t column = item % perRow;
        const bool useLast = lastRowIncomplete && indexOfIncompleteRow && row == *indexOfIncompleteRow &&
                             commonAlignment != RowAlignment::Justified;
        const double itemAlong = vertical ? itemSize.width : itemSize.height;
        const double itemCross = vertical ? itemSize.height : itemSize.width;
        const double alongPosition =
            (useLast ? lastRowBeginMargin : beginMargin) +
            (itemAlong + (useLast ? lastRowActualGap : actualGap)) * static_cast<double>(column);
        const double crossPosition = otherMargin + (itemCross + lineSpacing) * static_cast<double>(row);
        return {
            vertical ? alongPosition : crossPosition,
            vertical ? crossPosition : alongPosition,
            itemSize.width,
            itemSize.height,
        };
    }
    if (item >= rowOfItem.size()) {
        return {};
    }
    const auto &row = rows[rowOfItem[item]];
    const auto &frame = items[item].frame;
    return {
        row.rowFrame.origin.x + frame.origin.x,
        row.rowFrame.origin.y + frame.origin.y,
        frame.size.width,
        frame.size.height
    };
}

} // namespace uiui::detail::flowLayout
