//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/Button/Internal/Text.h"
#include "UiUi/Text/StringLayout/StringLayout.h"
#include <cmath>
#include <string>
#include <unordered_map>
#include <stdexcept>

namespace uiui::detail::button {
namespace {
std::shared_ptr<const StringLayout> makeLayout(
    std::string_view text,
    double fontSize,
    FontWeight weight,
    ipr::Color color,
    size_t lines,
    const std::optional<Font> &font
) {
    if (!typeset::TextLayout::isSupported()) {
        throw std::runtime_error("Button text requires a native text implementation on this platform");
    }
    ParagraphStyle paragraph;
    paragraph.alignment = TextAlignment::Left;
    paragraph.lineBreakMode = LineBreakMode::TruncatingTail;
    TextAttributes attributes;
    attributes.font = font ? *font : Font::systemFont(fontSize, weight);
    attributes.foregroundColor = Color(color);
    attributes.paragraphStyle = paragraph;
    typeset::LayoutConstraints constraints;
    constraints.size.width = 1000000;
    constraints.maximumNumberOfLines = lines;
    return StringLayout::create(AttributedString(std::string(text), attributes), {}, constraints);
}
} // namespace

ipr::Size measureText(
    std::string_view text, double fontSize, FontWeight weight, size_t lines, const std::optional<Font> &font
) {
    if (text.empty()) {
        return {};
    }

    // A button measures its title several times a layout pass (fitting, content and title
    // rectangles), and the size depends only on the text, font and line limit. Buttons live on the owning
    // thread; the cache is per thread and bounded.
    struct Key {
        std::string text;
        double fontSize;
        FontWeight weight;
        size_t lines;
        std::optional<Font> font;

        bool operator==(const Key &) const = default;
    };

    struct KeyHash {
        size_t operator()(const Key &key) const {
            return std::hash<std::string>{}(key.text) ^ (std::hash<double>{}(key.fontSize) << 1) ^
                   (static_cast<size_t>(key.weight) << 2) ^ (key.lines << 3);
        }
    };

    thread_local std::unordered_map<Key, ipr::Size, KeyHash> measured;
    Key key{std::string(text), fontSize, weight, lines, font};
    if (const auto found = measured.find(key); found != measured.end()) {
        return found->second;
    }
    ipr::Size result;
    if (const auto layout = makeLayout(text, fontSize, weight, {0, 0, 0, 1}, lines, font)) {
        const auto size = layout->size();
        // The typographic size; the button rounds it up to its display's pixels.
        result = size;
    }
    if (measured.size() >= 512) {
        measured.clear();
    }
    measured.emplace(std::move(key), result);
    return result;
}

} // namespace uiui::detail::button
