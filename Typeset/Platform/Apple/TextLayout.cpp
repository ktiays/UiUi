//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/TextLayout.h"
#include "Typeset/Platform/Apple/CFHandle.h"
#include "Typeset/Source/Validation.h"
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <algorithm>
#include <stdexcept>
#include <thread>

namespace typeset {
using detail::CFHandle;

namespace {
bool forcesLeftToRight(CFBundleRef bundle) {
    if (CFPreferencesGetAppBooleanValue(
            CFSTR("NSForceLeftToRightWritingDirection"), kCFPreferencesCurrentApplication, nullptr
        )) {
        return true;
    }
    CFTypeRef value =
        CFBundleGetValueForInfoDictionaryKey(bundle, CFSTR("NSForceLeftToRightWritingDirection"));
    if (!value) {
        return false;
    }
    const CFTypeID type = CFGetTypeID(value);
    if (type == CFBooleanGetTypeID()) {
        return CFBooleanGetValue(static_cast<CFBooleanRef>(value));
    }
    if (type == CFNumberGetTypeID()) {
        int number = 0;
        return CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberIntType, &number) && number != 0;
    }
    if (type == CFStringGetTypeID()) {
        const auto string = static_cast<CFStringRef>(value);
        if (CFStringGetLength(string) < 1) {
            return false;
        }
        const UniChar first = CFStringGetCharacterAtIndex(string, 0);
        return first == 'Y' || first == 'y';
    }
    return false;
}

WritingDirection resolveDefaultWritingDirection() {
    if (CFPreferencesGetAppBooleanValue(
            CFSTR("NSForceRightToLeftWritingDirection"), kCFPreferencesCurrentApplication, nullptr
        )) {
        return WritingDirection::RightToLeft;
    }
    CFBundleRef bundle = CFBundleGetMainBundle();
    if (!bundle) {
        return WritingDirection::LeftToRight;
    }
    CFHandle localizations(CFBundleCopyBundleLocalizations(bundle));
    if (!localizations) {
        return WritingDirection::LeftToRight;
    }
    CFHandle preferred(CFBundleCopyPreferredLocalizationsFromArray(localizations.get()));
    if (!preferred || CFArrayGetCount(preferred.get()) < 1) {
        return WritingDirection::LeftToRight;
    }
    const auto language = static_cast<CFStringRef>(CFArrayGetValueAtIndex(preferred.get(), 0));
    if (!language || CFStringGetLength(language) == 0 ||
        CFLocaleGetLanguageCharacterDirection(language) != kCFLocaleLanguageDirectionRightToLeft) {
        return WritingDirection::LeftToRight;
    }
    return forcesLeftToRight(bundle) ? WritingDirection::LeftToRight : WritingDirection::RightToLeft;
}

WritingDirection defaultWritingDirection() {
    static const WritingDirection direction = resolveDefaultWritingDirection();
    return direction;
}

CTTextAlignment nativeAlignment(TextAlignment alignment) {
    switch (alignment) {
        case TextAlignment::Natural:
            // UILabel draws with NSStringDrawing without the private option that makes natural alignment
            // follow each line's direction. The Core Text engine then flushes a natural line toward the
            // default writing direction, whatever the paragraph's own direction: an Arabic paragraph in a
            // left-to-right application keeps its right-to-left glyph order and starts at the left edge.
            return defaultWritingDirection() == WritingDirection::RightToLeft ? kCTTextAlignmentRight
                                                                              : kCTTextAlignmentLeft;
        case TextAlignment::Left:
            return kCTTextAlignmentLeft;
        case TextAlignment::Center:
            return kCTTextAlignmentCenter;
        case TextAlignment::Right:
            return kCTTextAlignmentRight;
        case TextAlignment::Justified:
            return kCTTextAlignmentJustified;
    }
    return kCTTextAlignmentNatural;
}

CTWritingDirection nativeDirection(WritingDirection direction) {
    switch (direction) {
        case WritingDirection::Natural:
            return kCTWritingDirectionNatural;
        case WritingDirection::LeftToRight:
            return kCTWritingDirectionLeftToRight;
        case WritingDirection::RightToLeft:
            return kCTWritingDirectionRightToLeft;
    }
    return kCTWritingDirectionNatural;
}

// Lines always wrap; the last visible line's truncation is applied separately.
CTParagraphStyleRef createParagraphStyle(const ParagraphStyle &style) {
    const CTTextAlignment alignment = nativeAlignment(style.alignment);
    const CTLineBreakMode wrapping = style.lineBreakMode == LineBreakMode::CharWrapping
                                         ? kCTLineBreakByCharWrapping
                                         : kCTLineBreakByWordWrapping;
    const CTWritingDirection direction = nativeDirection(style.baseWritingDirection);
    const CGFloat lineSpacing = style.lineSpacing;
    const CGFloat paragraphSpacing = style.paragraphSpacing;
    const CGFloat paragraphSpacingBefore = style.paragraphSpacingBefore;
    const CGFloat minimumLineHeight = style.minimumLineHeight;
    const CGFloat maximumLineHeight = style.maximumLineHeight;
    const CGFloat lineHeightMultiple = style.lineHeightMultiple;
    const CGFloat firstLineHeadIndent = style.firstLineHeadIndent;
    const CGFloat headIndent = style.headIndent;
    const CTParagraphStyleSetting settings[] = {
        {kCTParagraphStyleSpecifierAlignment, sizeof(alignment), &alignment},
        {kCTParagraphStyleSpecifierLineBreakMode, sizeof(wrapping), &wrapping},
        {kCTParagraphStyleSpecifierBaseWritingDirection, sizeof(direction), &direction},
        {kCTParagraphStyleSpecifierLineSpacingAdjustment, sizeof(lineSpacing), &lineSpacing},
        {kCTParagraphStyleSpecifierParagraphSpacing, sizeof(paragraphSpacing), &paragraphSpacing},
        {kCTParagraphStyleSpecifierParagraphSpacingBefore,
         sizeof(paragraphSpacingBefore),
         &paragraphSpacingBefore},
        {kCTParagraphStyleSpecifierMinimumLineHeight, sizeof(minimumLineHeight), &minimumLineHeight},
        {kCTParagraphStyleSpecifierMaximumLineHeight, sizeof(maximumLineHeight), &maximumLineHeight},
        {kCTParagraphStyleSpecifierLineHeightMultiple, sizeof(lineHeightMultiple), &lineHeightMultiple},
        {kCTParagraphStyleSpecifierFirstLineHeadIndent, sizeof(firstLineHeadIndent), &firstLineHeadIndent},
        {kCTParagraphStyleSpecifierHeadIndent, sizeof(headIndent), &headIndent},
    };
    return CTParagraphStyleCreate(settings, sizeof(settings) / sizeof(settings[0]));
}

CTLineTruncationType truncationType(LineBreakMode mode) {
    switch (mode) {
        case LineBreakMode::TruncatingHead:
            return kCTLineTruncationStart;
        case LineBreakMode::TruncatingMiddle:
            return kCTLineTruncationMiddle;
        default:
            return kCTLineTruncationEnd;
    }
}

bool truncates(LineBreakMode mode) {
    return mode == LineBreakMode::TruncatingHead || mode == LineBreakMode::TruncatingTail ||
           mode == LineBreakMode::TruncatingMiddle;
}

// The fraction of the free width placed before a line of this alignment. A natural alignment follows the
// default writing direction, not the paragraph's.
double flushFactor(TextAlignment alignment) {
    switch (alignment) {
        case TextAlignment::Center:
            return 0.5;
        case TextAlignment::Right:
            return 1;
        case TextAlignment::Left:
        case TextAlignment::Justified:
            return 0;
        case TextAlignment::Natural:
            break;
    }
    return defaultWritingDirection() == WritingDirection::RightToLeft ? 1 : 0;
}

// A run's font leading, which CoreText fonts do not carry when a Typeset font overrides it.
const CFStringRef leadingAttributeName = CFSTR("TypesetFontLeading");

// The largest font leading of a line's runs.
double lineLeading(CTLineRef line) {
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    double leading = -INFINITY;
    for (CFIndex index = 0; index < CFArrayGetCount(runs); ++index) {
        auto run = static_cast<CTRunRef>(CFArrayGetValueAtIndex(runs, index));
        CFDictionaryRef attributes = CTRunGetAttributes(run);
        double value = 0;
        if (auto number = static_cast<CFNumberRef>(CFDictionaryGetValue(attributes, leadingAttributeName))) {
            CFNumberGetValue(number, kCFNumberDoubleType, &value);
        } else if (auto font =
                       static_cast<CTFontRef>(CFDictionaryGetValue(attributes, kCTFontAttributeName))) {
            value = CTFontGetLeading(font);
        }
        leading = std::max(leading, value);
    }
    return std::isfinite(leading) ? leading : 0;
}

class BitmapContext {
    public:
    BitmapContext(size_t width, size_t height) : pixels_(width * height * 4, 0) {
        CFHandle space(CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
        context_ = CFHandle(CGBitmapContextCreate(
            pixels_.data(),
            width,
            height,
            8,
            width * 4,
            space.get(),
            kCGBitmapByteOrder32Little | static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedFirst)
        ));
    }

    CGContextRef get() const {
        return context_.get();
    }

    std::vector<uint8_t> takePixels() {
        context_ = CFHandle<CGContextRef>();
        return std::move(pixels_);
    }

    private:
    std::vector<uint8_t> pixels_;
    CFHandle<CGContextRef> context_;
};
} // namespace

struct TextLayout::Storage {
    std::vector<CFHandle<CTLineRef>> nativeLines;
    std::vector<LineMetrics> metrics;
    Size size;
    bool overflowing = false;
    bool truncated = false;
    size_t length = 0;
    // Composed character boundaries of the text, in UTF-16 offsets.
    std::vector<size_t> boundaries;
    std::thread::id owner = std::this_thread::get_id();
    // How far each line's drawing reaches above and below its baseline: the larger of its ascent
    // or descent and its glyphs' path bounds, which include stacked marks. Measured on the first
    // region drawn, on the owning thread.
    mutable std::vector<std::pair<double, double>> inkExtents;

    const std::vector<std::pair<double, double>> &lineInkExtents() const {
        if (inkExtents.size() != nativeLines.size()) {
            inkExtents.clear();
            inkExtents.reserve(nativeLines.size());
            for (size_t index = 0; index < nativeLines.size(); ++index) {
                const CGRect ink =
                    CTLineGetBoundsWithOptions(nativeLines[index].get(), kCTLineBoundsUseGlyphPathBounds);
                const double above =
                    std::max(metrics[index].ascent, CGRectIsNull(ink) ? 0.0 : double(CGRectGetMaxY(ink)));
                const double below =
                    std::max(metrics[index].descent, CGRectIsNull(ink) ? 0.0 : double(-CGRectGetMinY(ink)));
                inkExtents.emplace_back(above, below);
            }
        }
        return inkExtents;
    }

    void requireOwner() const {
        if (std::this_thread::get_id() != owner) {
            throw std::logic_error("TextLayout platform queries require the creating thread");
        }
    }

    // The layout ends at the last line's descent: no leading follows it, as UILabel measures.
    void append(CTLineRef line, Point baseline, CFRange range, bool isTruncated, double leading) {
        LineMetrics metric;
        metric.location = static_cast<size_t>(range.location);
        metric.length = static_cast<size_t>(range.length);
        metric.baseline = baseline;
        CGFloat ascent = 0;
        CGFloat descent = 0;
        metric.width = CTLineGetTypographicBounds(line, &ascent, &descent, nullptr);
        metric.ascent = ascent;
        metric.descent = descent;
        metric.leading = leading;
        metric.truncated = isTruncated;
        append(line, metric);
    }

    void append(CTLineRef line, const LineMetrics &metric) {
        size.width = std::max(size.width, metric.width);
        size.height = std::max(size.height, metric.baseline.y + metric.descent);
        nativeLines.emplace_back(static_cast<CTLineRef>(CFRetain(line)));
        metrics.push_back(metric);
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
    CFHandle text(CFAttributedStringCreateMutable(kCFAllocatorDefault, 0));
    CFAttributedStringBeginEditing(text.get());
    CFHandle space(CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
    // The paragraph attributes of each UTF-16 position, for the truncation of the last line.
    std::vector<std::pair<CFIndex, const TextAttributes *>> runStarts;
    for (const auto &run : string.runs()) {
        if (run.text.empty()) {
            continue;
        }
        if (run.text.size() > detail::maximumRunBytes || !detail::isValidAttributes(run.attributes)) {
            return nullptr;
        }
        CFHandle runText(CFStringCreateWithBytes(
            kCFAllocatorDefault,
            reinterpret_cast<const UInt8 *>(run.text.data()),
            static_cast<CFIndex>(run.text.size()),
            kCFStringEncodingUTF8,
            false
        ));
        if (!runText) {
            return nullptr;
        }
        const CFIndex start = CFAttributedStringGetLength(text.get());
        CFAttributedStringReplaceString(text.get(), CFRangeMake(start, 0), runText.get());
        const CFRange range = CFRangeMake(start, CFStringGetLength(runText.get()));
        const auto &attributes = run.attributes;
        const auto color = attributes.foregroundColor;
        const CGFloat components[] = {color.red, color.green, color.blue, color.alpha};
        CFHandle foreground(CGColorCreate(space.get(), components));
        CFHandle paragraph(createParagraphStyle(attributes.paragraphStyle));
        CFAttributedStringSetAttribute(
            text.get(), range, kCTFontAttributeName, static_cast<CTFontRef>(attributes.font.platformFont())
        );
        CFAttributedStringSetAttribute(text.get(), range, kCTForegroundColorAttributeName, foreground.get());
        CFAttributedStringSetAttribute(text.get(), range, kCTParagraphStyleAttributeName, paragraph.get());
        const double leading = attributes.font.leading();
        CFHandle leadingNumber(CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &leading));
        CFAttributedStringSetAttribute(text.get(), range, leadingAttributeName, leadingNumber.get());
        if (attributes.kern != 0) {
            const CGFloat kern = attributes.kern;
            CFHandle number(CFNumberCreate(kCFAllocatorDefault, kCFNumberCGFloatType, &kern));
            CFAttributedStringSetAttribute(text.get(), range, kCTKernAttributeName, number.get());
        }
        runStarts.emplace_back(start, &attributes);
    }
    CFAttributedStringEndEditing(text.get());
    const CFIndex length = CFAttributedStringGetLength(text.get());
    const auto attributesAt = [&](CFIndex index) -> const TextAttributes & {
        auto found =
            std::upper_bound(runStarts.begin(), runStarts.end(), index, [](CFIndex value, const auto &run) {
                return value < run.first;
            });
        return *(found == runStarts.begin() ? found : found - 1)->second;
    };

    auto storage = std::make_shared<Storage>();
    storage->length = static_cast<size_t>(length);
    CFStringRef characters = CFAttributedStringGetString(text.get());
    storage->boundaries.push_back(0);
    for (CFIndex index = 0; index < length;) {
        const CFRange composed = CFStringGetRangeOfComposedCharactersAtIndex(characters, index);
        index = composed.location + composed.length;
        storage->boundaries.push_back(static_cast<size_t>(index));
    }
    if (length == 0) {
        return std::shared_ptr<const TextLayout>(new TextLayout(std::move(storage)));
    }

    // Set every line in the width, then keep the lines the height and the line limit admit.
    const double width = constraints.size.width;
    const double frameHeight = detail::maximumLayoutExtent;
    CFHandle setter(CTFramesetterCreateWithAttributedString(text.get()));
    CFHandle path(CGPathCreateWithRect(CGRectMake(0, 0, width, frameHeight), nullptr));
    CFHandle frame(CTFramesetterCreateFrame(setter.get(), CFRangeMake(0, 0), path.get(), nullptr));
    CFArrayRef lines = CTFrameGetLines(frame.get());
    const CFIndex count = CFArrayGetCount(lines);
    std::vector<CGPoint> origins(static_cast<size_t>(count));
    if (count > 0) {
        CTFrameGetLineOrigins(frame.get(), CFRangeMake(0, 0), origins.data());
    }
    if (count == 0) {
        return std::shared_ptr<const TextLayout>(new TextLayout(std::move(storage)));
    }
    // The frame breaks and aligns the lines but rounds their origins to whole points. The lines are
    // stacked as TextKit stacks line fragments instead: a line is as tall as its ascent, descent and
    // leading, scaled by the line height multiple and limited to the paragraph's line heights with
    // the extra height above the text; the line spacing follows every line, and paragraphs add
    // their spacing after and before.
    const auto isSeparator = [&](CFIndex index) {
        const UniChar character = CFStringGetCharacterAtIndex(characters, index);
        return character == '\n' || character == '\r' || character == 0x2029 || character == 0x85;
    };
    std::vector<double> baselines(static_cast<size_t>(count));
    std::vector<double> leadings(static_cast<size_t>(count));
    double top = 0;
    for (CFIndex index = 0; index < count; ++index) {
        auto line = static_cast<CTLineRef>(CFArrayGetValueAtIndex(lines, index));
        const CFRange range = CTLineGetStringRange(line);
        const auto &paragraph = attributesAt(range.location).paragraphStyle;
        if (index > 0 && range.location > 0 && isSeparator(range.location - 1)) {
            top += paragraph.paragraphSpacingBefore;
        }
        CGFloat ascent = 0;
        CGFloat descent = 0;
        CTLineGetTypographicBounds(line, &ascent, &descent, nullptr);
        const double leading = lineLeading(line);
        leadings[static_cast<size_t>(index)] = leading;
        double height = ascent + descent + leading;
        if (paragraph.lineHeightMultiple > 0) {
            height *= paragraph.lineHeightMultiple;
        }
        if (paragraph.minimumLineHeight > 0) {
            height = std::max(height, paragraph.minimumLineHeight);
        }
        if (paragraph.maximumLineHeight > 0) {
            height = std::min(height, paragraph.maximumLineHeight);
        }
        baselines[static_cast<size_t>(index)] = top + height - descent - leading;
        top += height + paragraph.lineSpacing;
        const CFIndex end = range.location + range.length;
        if (end >= length || (end > 0 && isSeparator(end - 1))) {
            top += paragraph.paragraphSpacing;
        }
    }
    size_t visible = 0;
    for (CFIndex index = 0; index < count; ++index) {
        if (constraints.maximumNumberOfLines && visible == constraints.maximumNumberOfLines) {
            break;
        }
        auto line = static_cast<CTLineRef>(CFArrayGetValueAtIndex(lines, index));
        CGFloat descent = 0;
        CTLineGetTypographicBounds(line, nullptr, &descent, nullptr);
        const double bottom = baselines[static_cast<size_t>(index)] + descent;
        if (visible > 0 && bottom > constraints.size.height + 0.000001) {
            break;
        }
        ++visible;
    }
    const auto lastRange =
        CTLineGetStringRange(static_cast<CTLineRef>(CFArrayGetValueAtIndex(lines, visible - 1)));
    const bool leftOver = lastRange.location + lastRange.length < length;
    storage->overflowing = leftOver;
    for (size_t index = 0; index < visible; ++index) {
        auto line = static_cast<CTLineRef>(CFArrayGetValueAtIndex(lines, static_cast<CFIndex>(index)));
        const Point baseline{origins[index].x, baselines[index]};
        const CFRange range = CTLineGetStringRange(line);
        const auto &paragraph = attributesAt(range.location).paragraphStyle;
        if (index + 1 < visible || !leftOver ||
            (!truncates(paragraph.lineBreakMode) && paragraph.lineBreakMode != LineBreakMode::Clipping)) {
            storage->append(line, baseline, range, false, leadings[index]);
            storage->overflowing |= storage->metrics.back().width > width + 0.000001;
            continue;
        }
        // The last visible line shows the rest of its paragraph, clipped or truncated to the width.
        CFIndex paragraphEnd = 0;
        CFIndex contentsEnd = 0;
        CFStringGetParagraphBounds(
            characters, CFRangeMake(range.location, 0), nullptr, &paragraphEnd, &contentsEnd
        );
        const CFRange rest =
            CFRangeMake(range.location, std::max(contentsEnd, range.location + 1) - range.location);
        CFHandle restText(CFAttributedStringCreateWithSubstring(kCFAllocatorDefault, text.get(), rest));
        CFHandle restLine(CTLineCreateWithAttributedString(restText.get()));
        const double restWidth = CTLineGetTypographicBounds(restLine.get(), nullptr, nullptr, nullptr);
        CFHandle<CTLineRef> truncatedLine;
        // UILabel ends a tail-truncated last line with the ellipsis whenever text follows it, also
        // when the line ends its own paragraph; head and middle truncation only shorten a paragraph
        // that does not fit.
        const bool endsBeforeHiddenText = paragraphEnd < length;
        const bool tailMarksHiddenText =
            paragraph.lineBreakMode == LineBreakMode::TruncatingTail && endsBeforeHiddenText;
        if (truncates(paragraph.lineBreakMode) && (restWidth > width || tailMarksHiddenText)) {
            const auto type = truncationType(paragraph.lineBreakMode);
            const CFIndex tokenIndex =
                type == kCTLineTruncationStart ? rest.location : rest.location + rest.length - 1;
            CFHandle tokenText(CFAttributedStringCreate(
                kCFAllocatorDefault,
                CFSTR("…"),
                CFAttributedStringGetAttributes(text.get(), tokenIndex, nullptr)
            ));
            CFHandle token(CTLineCreateWithAttributedString(tokenText.get()));
            if (restWidth > width) {
                truncatedLine = CFHandle(CTLineCreateTruncatedLine(restLine.get(), width, type, token.get()));
            } else {
                // The whole paragraph and the ellipsis after it, shortened at its end when the two
                // together are wider than the line.
                CFHandle marked(CFAttributedStringCreateMutableCopy(kCFAllocatorDefault, 0, restText.get()));
                CFAttributedStringReplaceAttributedString(
                    marked.get(), CFRangeMake(CFAttributedStringGetLength(marked.get()), 0), tokenText.get()
                );
                CFHandle markedLine(CTLineCreateWithAttributedString(marked.get()));
                const double markedWidth =
                    CTLineGetTypographicBounds(markedLine.get(), nullptr, nullptr, nullptr);
                truncatedLine =
                    markedWidth <= width
                        ? std::move(markedLine)
                        : CFHandle(CTLineCreateTruncatedLine(markedLine.get(), width, type, token.get()));
            }
        }
        CTLineRef shown = truncatedLine ? truncatedLine.get() : restLine.get();
        const double shownWidth = CTLineGetTypographicBounds(shown, nullptr, nullptr, nullptr);
        const double flush = flushFactor(paragraph.alignment);
        // A leading-aligned line keeps its indent; the others align the shown line in the width.
        const double x = flush == 0 ? baseline.x : std::max(0.0, width - shownWidth) * flush;
        storage->append(shown, {x, baseline.y}, rest, truncatedLine.get() != nullptr, lineLeading(shown));
        storage->truncated = truncatedLine.get() != nullptr;
        storage->overflowing |= shownWidth > width + 0.000001;
    }
    // A final paragraph separator starts an empty last line, as TextKit's extra line fragment.
    const size_t limit = constraints.maximumNumberOfLines;
    if (!leftOver && isSeparator(length - 1) && (limit == 0 || visible < limit)) {
        const auto &font = attributesAt(length - 1).font;
        LineMetrics metric;
        metric.location = static_cast<size_t>(length);
        metric.ascent = font.ascender();
        metric.descent = -font.descender();
        metric.leading = font.leading();
        metric.baseline = {0, top + metric.ascent};
        if (metric.baseline.y + metric.descent <= constraints.size.height + 0.000001) {
            CFHandle empty(CFAttributedStringCreate(kCFAllocatorDefault, CFSTR(""), nullptr));
            CFHandle line(CTLineCreateWithAttributedString(empty.get()));
            storage->append(line.get(), metric);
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
    return storage_->length;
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
    const CTLineRef native = storage_->nativeLines[chosen].get();
    const double x = point.x - line.baseline.x;
    const CFIndex index = CTLineGetStringIndexForPosition(native, CGPointMake(x, 0));
    if (index == kCFNotFound) {
        return std::nullopt;
    }
    size_t offset = std::clamp(static_cast<size_t>(index), line.location, line.location + line.length);
    auto boundary = std::lower_bound(storage_->boundaries.begin(), storage_->boundaries.end(), offset);
    if (boundary != storage_->boundaries.end() && *boundary != offset &&
        boundary != storage_->boundaries.begin()) {
        const auto previous = *(boundary - 1);
        const double left = CTLineGetOffsetForStringIndex(native, static_cast<CFIndex>(previous), nullptr);
        const double right = CTLineGetOffsetForStringIndex(native, static_cast<CFIndex>(*boundary), nullptr);
        offset = std::abs(x - left) <= std::abs(x - right) ? previous : *boundary;
    }
    return HitTestResult{offset, chosen, distance == 0 && x >= 0 && x <= line.width};
}

std::optional<CaretOffsets> TextLayout::caretOffsets(size_t lineIndex, size_t utf16Offset) const {
    storage_->requireOwner();
    if (lineIndex >= storage_->metrics.size() ||
        !std::binary_search(storage_->boundaries.begin(), storage_->boundaries.end(), utf16Offset)) {
        return std::nullopt;
    }
    const auto &line = storage_->metrics[lineIndex];
    if (line.truncated || utf16Offset < line.location || utf16Offset > line.location + line.length) {
        return std::nullopt;
    }
    CGFloat secondary = 0;
    const double primary = CTLineGetOffsetForStringIndex(
        storage_->nativeLines[lineIndex].get(), static_cast<CFIndex>(utf16Offset), &secondary
    );
    return CaretOffsets{line.baseline.x + primary, line.baseline.x + secondary};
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
    BitmapContext context(region.width, region.height);
    if (!context.get()) {
        return nullptr;
    }
    // The canvas transform moved by the region's origin, in whole pixels: every glyph keeps its
    // pixel phase, so the region holds the canvas bitmap's pixels.
    CGContextTranslateCTM(
        context.get(), -static_cast<CGFloat>(region.x), static_cast<CGFloat>(region.y + region.height)
    );
    CGContextScaleCTM(context.get(), scale, -scale);
    CGContextClipToRect(context.get(), CGRectMake(0, 0, canvasSize.width, canvasSize.height));
    CGContextSetShouldSmoothFonts(context.get(), false);
    // A region of the canvas draws only the lines that can reach it: a line's ink above and below
    // its baseline, with a quarter of its height more for antialiasing. The whole canvas draws
    // every line.
    const bool whole =
        region.x == 0 && region.y == 0 && region.width == pixels->width && region.height == pixels->height;
    const double regionTop = static_cast<double>(region.y) / scale;
    const double regionBottom = static_cast<double>(region.y + region.height) / scale;
    const auto &extents = whole ? storage_->inkExtents : storage_->lineInkExtents();
    for (size_t index = 0; index < storage_->nativeLines.size(); ++index) {
        const auto &line = storage_->metrics[index];
        const double baseline = offset.y + line.baseline.y;
        if (!whole) {
            const double pad = (line.ascent + line.descent) / 4;
            if (baseline + extents[index].second + pad < regionTop ||
                baseline - extents[index].first - pad > regionBottom) {
                continue;
            }
        }
        CGContextSaveGState(context.get());
        CGContextSetTextMatrix(context.get(), CGAffineTransformMakeScale(1, -1));
        CGContextSetTextPosition(context.get(), offset.x + line.baseline.x, baseline);
        CTLineDraw(storage_->nativeLines[index].get(), context.get());
        CGContextRestoreGState(context.get());
    }
    CGContextFlush(context.get());
    return std::make_shared<const Bitmap>(region.width, region.height, scale, context.takePixels());
}
} // namespace typeset
