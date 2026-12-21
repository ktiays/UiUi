//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/TextLayout.h"
#include "Typeset/Platform/Web/CanvasText.h"
#include "Typeset/Platform/Web/WebFont.h"
#include "Typeset/Source/Validation.h"
#include <algorithm>
#include <cmath>
#include <thread>

// The browser build's typesetter. The canvas measures and draws runs; this file breaks lines and
// stacks them. Lines break greedily at the opportunities the canvas bridge reports (after spaces,
// around ideographs, after hyphens), and an overlong word breaks between composed characters, as
// Core Text's word wrapping does. Lines are stacked and the last visible line truncated with the
// rules of the Apple backend (Platform/Apple/TextLayout.cpp), which states their UIKit sources.
//
// Bidirectional text: the browser orders a single run's characters; a line of several runs places
// them in logical order. Justified text is set flush left.
namespace typeset {
namespace {
using detail::canvas::GraphemeBoundary;
using detail::canvas::LineBreakOpportunity;

constexpr double tolerance = 0.000001;

bool isSeparator(char16_t character) {
    return character == '\n' || character == '\r' || character == 0x2029 || character == 0x85;
}

bool isTrailingSpace(char16_t character) {
    return character == ' ' || character == '\t' || character == 0x3000;
}

bool truncates(LineBreakMode mode) {
    return mode == LineBreakMode::TruncatingHead || mode == LineBreakMode::TruncatingTail ||
           mode == LineBreakMode::TruncatingMiddle;
}

// The fraction of the free width placed before a line. Natural alignment follows the default writing
// direction, left to right in the browser build.
double flushFactor(TextAlignment alignment) {
    switch (alignment) {
        case TextAlignment::Center:
            return 0.5;
        case TextAlignment::Right:
            return 1;
        case TextAlignment::Left:
        case TextAlignment::Justified:
        case TextAlignment::Natural:
            return 0;
    }
    return 0;
}

// Appends the UTF-16 form of valid UTF-8; false for malformed input.
bool appendUTF16(std::string_view text, std::u16string &out) {
    size_t index = 0;
    while (index < text.size()) {
        const auto lead = static_cast<unsigned char>(text[index]);
        char32_t code = 0;
        size_t count = 0;
        char32_t minimum = 0;
        if (lead < 0x80) {
            out.push_back(static_cast<char16_t>(lead));
            ++index;
            continue;
        } else if ((lead & 0xE0) == 0xC0) {
            code = lead & 0x1F;
            count = 1;
            minimum = 0x80;
        } else if ((lead & 0xF0) == 0xE0) {
            code = lead & 0x0F;
            count = 2;
            minimum = 0x800;
        } else if ((lead & 0xF8) == 0xF0) {
            code = lead & 0x07;
            count = 3;
            minimum = 0x10000;
        } else {
            return false;
        }
        if (index + count >= text.size()) {
            return false;
        }
        for (size_t offset = 1; offset <= count; ++offset) {
            const auto next = static_cast<unsigned char>(text[index + offset]);
            if ((next & 0xC0) != 0x80) {
                return false;
            }
            code = (code << 6) | (next & 0x3F);
        }
        if (code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
            return false;
        }
        if (code >= 0x10000) {
            code -= 0x10000;
            out.push_back(static_cast<char16_t>(0xD800 + (code >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00 + (code & 0x3FF)));
        } else {
            out.push_back(static_cast<char16_t>(code));
        }
        index += count + 1;
    }
    return true;
}

// A run of the text with its attributes and its canvas font.
struct Run {
    size_t start = 0;
    size_t end = 0;
    const TextAttributes *attributes = nullptr;
    int font = 0;
};

// Part of a drawn line: a range of the text, or the ellipsis of a truncated line, in one run's
// attributes, placed `x` points from the line's origin.
struct Piece {
    size_t start = 0;
    size_t end = 0;
    std::u16string token;
    size_t run = 0;
    double x = 0;
    double width = 0;
};

// A line as it is broken: its source range, the end of its visible text (trailing spaces and the
// paragraph separator excluded) and its paragraph.
struct BrokenLine {
    size_t start = 0;
    size_t end = 0;
    size_t contentEnd = 0;
    size_t paragraphContentsEnd = 0;
    bool firstInParagraph = false;
    bool rightToLeft = false;
};
} // namespace

struct TextLayout::Storage {
    std::u16string text;
    std::vector<TextAttributes> attributes;
    std::vector<Run> runs;
    std::vector<uint8_t> flags;
    std::vector<LineMetrics> metrics;
    std::vector<std::vector<Piece>> pieces;
    std::vector<bool> rightToLeft;
    Size size;
    bool overflowing = false;
    bool truncated = false;
    std::thread::id owner = std::this_thread::get_id();
    // The x offset of each composed-character boundary of a line, measured on first use.
    mutable std::vector<std::vector<std::pair<size_t, double>>> boundaryOffsets;

    size_t runAt(size_t index) const {
        auto found = std::upper_bound(runs.begin(), runs.end(), index, [](size_t value, const Run &run) {
            return value < run.start;
        });
        return found == runs.begin() ? 0 : static_cast<size_t>(found - runs.begin() - 1);
    }

    const TextAttributes &attributesAt(size_t index) const {
        return *runs[runAt(index)].attributes;
    }

    bool isGraphemeBoundary(size_t index) const {
        return index <= text.size() && (flags[index] & GraphemeBoundary);
    }

    // The advance of [start, end), measured run by run.
    double measure(size_t start, size_t end) const {
        double width = 0;
        for (size_t index = start < end ? runAt(start) : runs.size(); index < runs.size(); ++index) {
            const Run &run = runs[index];
            if (run.start >= end) {
                break;
            }
            const size_t from = std::max(start, run.start);
            const size_t to = std::min(end, run.end);
            if (from < to) {
                width +=
                    detail::canvas::measure(run.font, text.data() + from, to - from, run.attributes->kern);
            }
        }
        return width;
    }

    double measureToken(const std::u16string &token, size_t run) const {
        return detail::canvas::measure(
            runs[run].font, token.data(), token.size(), runs[run].attributes->kern
        );
    }

    size_t trimmedEnd(size_t start, size_t end) const {
        while (end > start && (isTrailingSpace(text[end - 1]) || isSeparator(text[end - 1]))) {
            --end;
        }
        return end;
    }

    // [start, end) split at run boundaries, placed from `x`.
    void appendPieces(std::vector<Piece> &line, size_t start, size_t end, double &x) const {
        for (size_t index = start < end ? runAt(start) : runs.size(); index < runs.size(); ++index) {
            const Run &run = runs[index];
            if (run.start >= end) {
                break;
            }
            Piece piece;
            piece.start = std::max(start, run.start);
            piece.end = std::min(end, run.end);
            if (piece.start >= piece.end) {
                continue;
            }
            piece.run = index;
            piece.x = x;
            piece.width = measure(piece.start, piece.end);
            x += piece.width;
            line.push_back(std::move(piece));
        }
    }

    void appendToken(std::vector<Piece> &line, size_t run, double &x) const {
        Piece piece;
        piece.token = u"…";
        piece.run = run;
        piece.x = x;
        piece.width = measureToken(piece.token, run);
        x += piece.width;
        line.push_back(std::move(piece));
    }

    // The ascent, descent and leading of the runs [start, end) shows, or of the run at `start` for
    // an empty range.
    void lineMetrics(size_t start, size_t end, LineMetrics &metric) const {
        metric.ascent = 0;
        metric.descent = 0;
        double leading = -INFINITY;
        const size_t last = std::max(end, start + 1);
        for (size_t index = runAt(start); index < runs.size(); ++index) {
            const Run &run = runs[index];
            if (run.start >= last && index != runAt(start)) {
                break;
            }
            const Font &font = run.attributes->font;
            metric.ascent = std::max(metric.ascent, font.ascender());
            metric.descent = std::max(metric.descent, -font.descender());
            leading = std::max(leading, font.leading());
        }
        metric.leading = std::isfinite(leading) ? leading : 0;
    }

    // The end of the line that starts at `start` and fits `available` points: the last break
    // opportunity that fits, else the last composed character that does (at least one).
    size_t breakLine(size_t start, size_t contentsEnd, double available, LineBreakMode mode) const {
        const auto fits = [&](size_t end) {
            return measure(start, trimmedEnd(start, end)) <= available + tolerance;
        };
        if (fits(contentsEnd)) {
            return contentsEnd;
        }
        const uint8_t opportunity =
            mode == LineBreakMode::CharWrapping ? GraphemeBoundary : LineBreakOpportunity;
        std::vector<size_t> candidates;
        for (size_t index = start + 1; index < contentsEnd; ++index) {
            if ((flags[index] & opportunity) && (flags[index] & GraphemeBoundary)) {
                candidates.push_back(index);
            }
        }
        // The last fitting candidate: widths grow with the end.
        size_t low = 0;
        size_t high = candidates.size();
        while (low < high) {
            const size_t middle = (low + high) / 2;
            if (fits(candidates[middle])) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        if (low > 0) {
            return candidates[low - 1];
        }
        // An overlong word breaks between composed characters.
        const size_t limit = candidates.empty() ? contentsEnd : candidates.front();
        std::vector<size_t> graphemes;
        for (size_t index = start + 1; index <= limit; ++index) {
            if (flags[index] & GraphemeBoundary) {
                graphemes.push_back(index);
            }
        }
        low = 0;
        high = graphemes.size();
        while (low < high) {
            const size_t middle = (low + high) / 2;
            if (fits(graphemes[middle])) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        return low > 0 ? graphemes[low - 1] : (graphemes.empty() ? contentsEnd : graphemes.front());
    }

    // Composed-character boundaries of [start, end], ascending.
    std::vector<size_t> graphemeBoundaries(size_t start, size_t end) const {
        std::vector<size_t> result;
        for (size_t index = start; index <= end; ++index) {
            if (flags[index] & GraphemeBoundary) {
                result.push_back(index);
            }
        }
        return result;
    }

    // The rest of a paragraph [start, end) truncated to `width` with an ellipsis in the token run's
    // attributes; `marksEnd` keeps the whole text and adds the ellipsis after it when both fit.
    std::vector<Piece>
    truncate(size_t start, size_t end, double width, LineBreakMode mode, bool marksEnd) const {
        std::vector<Piece> line;
        double x = 0;
        const size_t tokenRun = runAt(mode == LineBreakMode::TruncatingHead ? start : end - 1);
        const double token = measureToken(u"…", tokenRun);
        const auto boundaries = graphemeBoundaries(start, end);
        if (marksEnd && measure(start, end) + token <= width + tolerance) {
            appendPieces(line, start, end, x);
            appendToken(line, tokenRun, x);
            return line;
        }
        const double budget = width - token;
        // The longest prefix of [start, end) within `limit`.
        const auto prefixEnd = [&](double limit) {
            size_t low = 0;
            size_t high = boundaries.size();
            while (low < high) {
                const size_t middle = (low + high) / 2;
                if (measure(start, trimmedEnd(start, boundaries[middle])) <= limit + tolerance) {
                    low = middle + 1;
                } else {
                    high = middle;
                }
            }
            return low > 0 ? trimmedEnd(start, boundaries[low - 1]) : start;
        };
        // The longest suffix of [start, end) within `limit`.
        const auto suffixStart = [&](double limit) {
            size_t low = 0;
            size_t high = boundaries.size();
            while (low < high) {
                const size_t middle = (low + high) / 2;
                if (measure(boundaries[middle], end) <= limit + tolerance) {
                    high = middle;
                } else {
                    low = middle + 1;
                }
            }
            return low < boundaries.size() ? boundaries[low] : end;
        };
        if (mode == LineBreakMode::TruncatingHead) {
            appendToken(line, tokenRun, x);
            appendPieces(line, suffixStart(budget), end, x);
        } else if (mode == LineBreakMode::TruncatingMiddle) {
            const size_t head = prefixEnd(budget / 2);
            appendPieces(line, start, head, x);
            appendToken(line, tokenRun, x);
            appendPieces(line, suffixStart(budget - measure(start, head)), end, x);
        } else {
            appendPieces(line, start, prefixEnd(budget), x);
            appendToken(line, tokenRun, x);
        }
        return line;
    }

    void append(const LineMetrics &metric, std::vector<Piece> line, bool isRightToLeft) {
        size.width = std::max(size.width, metric.width);
        size.height = std::max(size.height, metric.baseline.y + metric.descent);
        metrics.push_back(metric);
        pieces.push_back(std::move(line));
        rightToLeft.push_back(isRightToLeft);
    }

    void requireOwner() const {
        if (std::this_thread::get_id() != owner) {
            throw std::logic_error("TextLayout platform queries require the creating thread");
        }
    }

    const std::vector<std::pair<size_t, double>> &offsets(size_t lineIndex) const {
        boundaryOffsets.resize(metrics.size());
        auto &result = boundaryOffsets[lineIndex];
        if (result.empty()) {
            const auto &line = metrics[lineIndex];
            size_t textEnd = line.location + line.length;
            while (textEnd > line.location && isSeparator(text[textEnd - 1])) {
                --textEnd;
            }
            for (const size_t boundary : graphemeBoundaries(line.location, line.location + line.length)) {
                result.emplace_back(boundary, measure(line.location, std::min(boundary, textEnd)));
            }
        }
        return result;
    }
};

TextLayout::TextLayout(std::shared_ptr<const Storage> storage) : storage_(std::move(storage)) {}

TextLayout::~TextLayout() = default;

bool TextLayout::isSupported() {
    return true;
}

std::shared_ptr<const TextLayout>
TextLayout::create(const AttributedString &string, const LayoutConstraints &constraints) {
    if (!detail::isValidConstraints(constraints.size)) {
        return nullptr;
    }
    auto storage = std::make_shared<Storage>();
    storage->attributes.reserve(string.runs().size());
    for (const auto &run : string.runs()) {
        if (run.text.empty()) {
            continue;
        }
        if (run.text.size() > detail::maximumRunBytes || !detail::isValidAttributes(run.attributes)) {
            return nullptr;
        }
        storage->attributes.push_back(run.attributes);
    }
    size_t attributeIndex = 0;
    for (const auto &run : string.runs()) {
        if (run.text.empty()) {
            continue;
        }
        Run value;
        value.start = storage->text.size();
        if (!appendUTF16(run.text, storage->text)) {
            return nullptr;
        }
        value.end = storage->text.size();
        value.attributes = &storage->attributes[attributeIndex++];
        value.font = detail::webFont(value.attributes->font).font();
        storage->runs.push_back(value);
    }
    const std::u16string &text = storage->text;
    const size_t length = text.size();
    if (length == 0) {
        storage->flags.assign(1, GraphemeBoundary);
        return std::shared_ptr<const TextLayout>(new TextLayout(std::move(storage)));
    }
    storage->flags = detail::canvas::segment(text.data(), length);

    // Break every paragraph into lines in the width.
    const double width = constraints.size.width;
    std::vector<BrokenLine> broken;
    for (size_t start = 0; start < length;) {
        size_t contentsEnd = start;
        while (contentsEnd < length && !isSeparator(text[contentsEnd])) {
            ++contentsEnd;
        }
        size_t paragraphEnd = contentsEnd;
        if (paragraphEnd < length) {
            paragraphEnd +=
                text[paragraphEnd] == '\r' && paragraphEnd + 1 < length && text[paragraphEnd + 1] == '\n' ? 2
                                                                                                          : 1;
        }
        const auto &paragraph = storage->attributesAt(start).paragraphStyle;
        bool rightToLeft = paragraph.baseWritingDirection == WritingDirection::RightToLeft;
        if (paragraph.baseWritingDirection == WritingDirection::Natural) {
            for (size_t index = start; index < contentsEnd; ++index) {
                char32_t code = text[index];
                if (code >= 0xD800 && code <= 0xDBFF && index + 1 < contentsEnd) {
                    code = 0x10000 + ((code - 0xD800) << 10) + (text[index + 1] - 0xDC00);
                }
                if (detail::canvas::isRightToLeft(code)) {
                    rightToLeft = true;
                    break;
                }
                if (detail::canvas::isLeftToRight(code)) {
                    break;
                }
            }
        }
        bool first = true;
        size_t lineStart = start;
        do {
            const double indent = first ? paragraph.firstLineHeadIndent : paragraph.headIndent;
            const size_t lineEnd =
                lineStart < contentsEnd
                    ? storage->breakLine(
                          lineStart, contentsEnd, std::max(0.0, width - indent), paragraph.lineBreakMode
                      )
                    : contentsEnd;
            BrokenLine line;
            line.start = lineStart;
            line.end = lineEnd == contentsEnd ? paragraphEnd : lineEnd;
            line.contentEnd = storage->trimmedEnd(lineStart, lineEnd);
            line.paragraphContentsEnd = contentsEnd;
            line.firstInParagraph = first;
            line.rightToLeft = rightToLeft;
            broken.push_back(line);
            lineStart = lineEnd;
            first = false;
        } while (lineStart < contentsEnd);
        start = paragraphEnd;
    }

    // Stack the lines as TextKit stacks line fragments (the Apple backend's rule): a line is as tall
    // as its ascent, descent and leading, scaled by the line height multiple and limited to the
    // paragraph's line heights; the line spacing follows every line, and paragraphs add their spacing
    // after and before.
    const size_t count = broken.size();
    std::vector<LineMetrics> stacked(count);
    double top = 0;
    for (size_t index = 0; index < count; ++index) {
        const BrokenLine &line = broken[index];
        const auto &paragraph = storage->attributesAt(line.start).paragraphStyle;
        if (index > 0 && line.start > 0 && isSeparator(text[line.start - 1])) {
            top += paragraph.paragraphSpacingBefore;
        }
        LineMetrics &metric = stacked[index];
        storage->lineMetrics(line.start, line.contentEnd, metric);
        double height = metric.ascent + metric.descent + metric.leading;
        if (paragraph.lineHeightMultiple > 0) {
            height *= paragraph.lineHeightMultiple;
        }
        if (paragraph.minimumLineHeight > 0) {
            height = std::max(height, paragraph.minimumLineHeight);
        }
        if (paragraph.maximumLineHeight > 0) {
            height = std::min(height, paragraph.maximumLineHeight);
        }
        metric.baseline.y = top + height - metric.descent - metric.leading;
        top += height + paragraph.lineSpacing;
        if (line.end >= length || (line.end > 0 && isSeparator(text[line.end - 1]))) {
            top += paragraph.paragraphSpacing;
        }
    }
    size_t visible = 0;
    for (size_t index = 0; index < count; ++index) {
        if (constraints.maximumNumberOfLines && visible == constraints.maximumNumberOfLines) {
            break;
        }
        if (visible > 0 &&
            stacked[index].baseline.y + stacked[index].descent > constraints.size.height + tolerance) {
            break;
        }
        ++visible;
    }
    const bool leftOver = broken[visible - 1].end < length;
    storage->overflowing = leftOver;
    for (size_t index = 0; index < visible; ++index) {
        const BrokenLine &line = broken[index];
        const auto &paragraph = storage->attributesAt(line.start).paragraphStyle;
        const double indent = line.firstInParagraph ? paragraph.firstLineHeadIndent : paragraph.headIndent;
        const double flush = flushFactor(paragraph.alignment);
        LineMetrics metric = stacked[index];
        metric.location = line.start;
        metric.length = line.end - line.start;
        if (index + 1 < visible || !leftOver ||
            (!truncates(paragraph.lineBreakMode) && paragraph.lineBreakMode != LineBreakMode::Clipping)) {
            std::vector<Piece> pieces;
            double x = 0;
            storage->appendPieces(pieces, line.start, line.contentEnd, x);
            metric.width = x;
            metric.baseline.x = indent + std::max(0.0, width - indent - x) * flush;
            storage->append(metric, std::move(pieces), line.rightToLeft);
            storage->overflowing |= metric.width > width + tolerance;
            continue;
        }
        // The last visible line shows the rest of its paragraph, clipped or truncated to the width.
        const size_t restEnd = std::max(line.paragraphContentsEnd, line.start + 1);
        const double restWidth = storage->measure(line.start, restEnd);
        const bool endsBeforeHiddenText = line.paragraphContentsEnd < length;
        const bool tailMarksHiddenText =
            paragraph.lineBreakMode == LineBreakMode::TruncatingTail && endsBeforeHiddenText;
        std::vector<Piece> pieces;
        bool isTruncated = false;
        if (truncates(paragraph.lineBreakMode) && (restWidth > width || tailMarksHiddenText)) {
            pieces =
                storage->truncate(line.start, restEnd, width, paragraph.lineBreakMode, restWidth <= width);
            isTruncated = true;
        } else {
            double x = 0;
            storage->appendPieces(pieces, line.start, restEnd, x);
        }
        double shownWidth = 0;
        for (const auto &piece : pieces) {
            shownWidth = std::max(shownWidth, piece.x + piece.width);
        }
        metric.width = shownWidth;
        metric.length = restEnd - line.start;
        metric.truncated = isTruncated;
        // A leading-aligned line keeps its indent; the others align the shown line in the width.
        metric.baseline.x = flush == 0 ? indent : std::max(0.0, width - shownWidth) * flush;
        storage->lineMetrics(line.start, restEnd, metric);
        storage->append(metric, std::move(pieces), line.rightToLeft);
        storage->truncated = isTruncated;
        storage->overflowing |= shownWidth > width + tolerance;
    }
    // A final paragraph separator starts an empty last line, as TextKit's extra line fragment.
    const size_t limit = constraints.maximumNumberOfLines;
    if (!leftOver && isSeparator(text[length - 1]) && (limit == 0 || visible < limit)) {
        const auto &font = storage->attributesAt(length - 1).font;
        LineMetrics metric;
        metric.location = length;
        metric.ascent = font.ascender();
        metric.descent = -font.descender();
        metric.leading = font.leading();
        metric.baseline = {0, top + metric.ascent};
        if (metric.baseline.y + metric.descent <= constraints.size.height + tolerance) {
            storage->append(metric, {}, false);
        } else {
            storage->overflowing = true;
        }
    }
    return std::shared_ptr<const TextLayout>(new TextLayout(std::move(storage)));
}

Size TextLayout::size() const {
    return storage_->size;
}

const std::vector<LineMetrics> &TextLayout::lines() const {
    return storage_->metrics;
}

bool TextLayout::isOverflowing() const {
    return storage_->overflowing;
}

bool TextLayout::isTruncated() const {
    return storage_->truncated;
}

size_t TextLayout::utf16Length() const {
    return storage_->text.size();
}

std::optional<HitTestResult> TextLayout::hitTest(Point point) const {
    storage_->requireOwner();
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || storage_->metrics.empty()) {
        return std::nullopt;
    }
    size_t chosen = 0;
    double distance = INFINITY;
    for (size_t index = 0; index < storage_->metrics.size(); ++index) {
        const auto &line = storage_->metrics[index];
        const double top = line.baseline.y - line.ascent;
        const double bottom = line.baseline.y + line.descent;
        const double candidate = std::max({top - point.y, point.y - bottom, 0.0});
        if (candidate < distance) {
            chosen = index;
            distance = candidate;
        }
    }
    const auto &line = storage_->metrics[chosen];
    if (line.truncated) {
        return std::nullopt;
    }
    const double x = point.x - line.baseline.x;
    const auto &offsets = storage_->offsets(chosen);
    if (offsets.empty()) {
        return HitTestResult{line.location, chosen, false};
    }
    size_t offset = offsets.front().first;
    double nearest = INFINITY;
    for (const auto &[boundary, position] : offsets) {
        if (std::abs(x - position) < nearest) {
            nearest = std::abs(x - position);
            offset = boundary;
        }
    }
    return HitTestResult{offset, chosen, distance == 0 && x >= 0 && x <= line.width};
}

std::optional<CaretOffsets> TextLayout::caretOffsets(size_t lineIndex, size_t utf16Offset) const {
    storage_->requireOwner();
    if (lineIndex >= storage_->metrics.size() || !storage_->isGraphemeBoundary(utf16Offset)) {
        return std::nullopt;
    }
    const auto &line = storage_->metrics[lineIndex];
    if (line.truncated || utf16Offset < line.location || utf16Offset > line.location + line.length) {
        return std::nullopt;
    }
    for (const auto &[boundary, position] : storage_->offsets(lineIndex)) {
        if (boundary == utf16Offset) {
            return CaretOffsets{line.baseline.x + position, line.baseline.x + position};
        }
    }
    return CaretOffsets{line.baseline.x, line.baseline.x};
}

bool TextLayout::isCreatingThread() const {
    return std::this_thread::get_id() == storage_->owner;
}

std::optional<PixelSize> TextLayout::canvasPixelSize(Size canvasSize, double scale) {
    return detail::canvasPixelSize(canvasSize, scale);
}

std::shared_ptr<const Bitmap> TextLayout::rasterize(Size canvasSize, double scale, Point offset) const {
    storage_->requireOwner();
    const auto pixels = detail::canvasPixelSize(canvasSize, scale);
    if (!pixels) {
        return nullptr;
    }
    return rasterize(canvasSize, scale, offset, {0, 0, pixels->width, pixels->height});
}

std::shared_ptr<const Bitmap>
TextLayout::rasterize(Size canvasSize, double scale, Point offset, PixelRect region) const {
    storage_->requireOwner();
    const auto pixels = detail::canvasPixelSize(canvasSize, scale);
    if (!pixels || !std::isfinite(offset.x) || !std::isfinite(offset.y) || region.width == 0 ||
        region.height == 0 || region.x > pixels->width || region.width > pixels->width - region.x ||
        region.y > pixels->height || region.height > pixels->height - region.y) {
        return nullptr;
    }
    const double width = static_cast<double>(region.width);
    const double height = static_cast<double>(region.height);
    if (width > detail::maximumBitmapExtent || height > detail::maximumBitmapExtent ||
        width * height > detail::maximumBitmapPixels) {
        return nullptr;
    }
    detail::canvas::beginDrawing(
        region.width,
        region.height,
        scale,
        static_cast<double>(region.x),
        static_cast<double>(region.y),
        canvasSize.width,
        canvasSize.height
    );
    // Only the lines that can reach the region: a line's ascent and descent, with half its height
    // more for marks and antialiasing.
    const double regionTop = static_cast<double>(region.y) / scale;
    const double regionBottom = static_cast<double>(region.y + region.height) / scale;
    for (size_t index = 0; index < storage_->metrics.size(); ++index) {
        const auto &line = storage_->metrics[index];
        const double baseline = offset.y + line.baseline.y;
        const double pad = (line.ascent + line.descent) / 2;
        if (baseline + line.descent + pad < regionTop || baseline - line.ascent - pad > regionBottom) {
            continue;
        }
        for (const auto &piece : storage_->pieces[index]) {
            const Run &run = storage_->runs[piece.run];
            const char16_t *characters =
                piece.token.empty() ? storage_->text.data() + piece.start : piece.token.data();
            const size_t count = piece.token.empty() ? piece.end - piece.start : piece.token.size();
            detail::canvas::drawText(
                run.font,
                characters,
                count,
                run.attributes->kern,
                offset.x + line.baseline.x + piece.x,
                baseline,
                run.attributes->foregroundColor,
                storage_->rightToLeft[index]
            );
        }
    }
    return std::make_shared<const Bitmap>(
        region.width, region.height, scale, detail::canvas::finishDrawing(region.width, region.height)
    );
}
} // namespace typeset
