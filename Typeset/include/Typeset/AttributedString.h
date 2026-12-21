//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Typeset/Color.h"
#include "Typeset/Font.h"
#include <string>
#include <string_view>
#include <vector>

namespace typeset {
enum class TextAlignment { Natural, Left, Center, Right, Justified };

enum class WritingDirection { Natural, LeftToRight, RightToLeft };

// How a paragraph wraps, and how the last visible line ends when text is left over, as
// NSLineBreakMode. Every mode wraps at word boundaries except CharWrapping; the truncating modes
// replace the hidden part of the last line with an ellipsis, and Clipping draws it past the edge.
enum class LineBreakMode {
    WordWrapping,
    CharWrapping,
    Clipping,
    TruncatingHead,
    TruncatingTail,
    TruncatingMiddle
};

// NSParagraphStyle. Lengths are points; zero leaves a height limit or multiple unset.
struct ParagraphStyle {
    TextAlignment alignment = TextAlignment::Natural;
    LineBreakMode lineBreakMode = LineBreakMode::WordWrapping;
    WritingDirection baseWritingDirection = WritingDirection::Natural;
    double lineSpacing = 0;
    double paragraphSpacing = 0;
    double paragraphSpacingBefore = 0;
    double minimumLineHeight = 0;
    double maximumLineHeight = 0;
    double lineHeightMultiple = 0;
    double firstLineHeadIndent = 0;
    double headIndent = 0;

    bool operator==(const ParagraphStyle &) const = default;
};

struct TextAttributes {
    Font font;
    Color foregroundColor;
    // Extra space after each character, in points.
    double kern = 0;
    // The style of the paragraph that starts in this run.
    ParagraphStyle paragraphStyle;

    bool operator==(const TextAttributes &) const = default;
};

struct AttributedRun {
    std::string text; // UTF-8.
    TextAttributes attributes;
};

// Text with attributes, as a sequence of runs. Offsets reported by layouts are UTF-16 code units
// of the concatenated text.
class AttributedString {
    public:
    AttributedString() = default;

    AttributedString(std::string text, TextAttributes attributes = {});

    void append(std::string_view text, const TextAttributes &attributes);

    const std::vector<AttributedRun> &runs() const {
        return runs_;
    }

    bool empty() const;

    // The concatenated UTF-8 text.
    std::string string() const;

    private:
    std::vector<AttributedRun> runs_;
};
} // namespace typeset
