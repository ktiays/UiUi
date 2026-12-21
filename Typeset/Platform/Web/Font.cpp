//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/Font.h"
#include "Typeset/Platform/Web/WebFont.h"
#include "Typeset/Source/Validation.h"
#include <bit>
#include <cstdio>
#include <stdexcept>
#include <unordered_map>

// The browser build's fonts: the page's system UI family (SF Pro in a browser on Apple platforms),
// through the canvas. Named faces are not looked up: the browser cannot report synchronously whether
// a local face exists.
namespace typeset {
namespace {
double validPointSize(double pointSize) {
    if (!std::isfinite(pointSize) || pointSize <= 0 || pointSize > 16384) {
        throw std::invalid_argument("A font size must be finite, positive and at most 16384 points");
    }
    return pointSize;
}

// CSS font weights, 100 for UltraLight through 900 for Black.
int cssWeight(FontWeight weight) {
    switch (weight) {
        case FontWeight::UltraLight:
            return 100;
        case FontWeight::Thin:
            return 200;
        case FontWeight::Light:
            return 300;
        case FontWeight::Regular:
            return 400;
        case FontWeight::Medium:
            return 500;
        case FontWeight::Semibold:
            return 600;
        case FontWeight::Bold:
            return 700;
        case FontWeight::Heavy:
            return 800;
        case FontWeight::Black:
            return 900;
    }
    return 400;
}

struct FontStorageKey {
    uint64_t pointSizeBits = 0;
    FontWeight weight = FontWeight::Regular;
    bool italic = false;
    bool hasLeading = false;
    uint64_t leadingBits = 0;

    bool operator==(const FontStorageKey &) const = default;
};

struct FontStorageKeyHash {
    size_t operator()(const FontStorageKey &key) const noexcept {
        uint64_t hash = 14695981039346656037ULL;
        const auto mix = [&](uint64_t value) {
            hash ^= value;
            hash *= 1099511628211ULL;
        };
        mix(key.pointSizeBits);
        mix(static_cast<uint64_t>(key.weight));
        mix(static_cast<uint64_t>(key.italic ? 1 : 0));
        mix(static_cast<uint64_t>(key.hasLeading ? 1 : 0));
        mix(key.leadingBits);
        return static_cast<size_t>(hash);
    }
};

uint64_t normalizedDoubleBits(double value) {
    return std::bit_cast<uint64_t>(value == 0.0 ? 0.0 : value);
}

std::shared_ptr<const Font::Storage>
makeStorage(double pointSize, FontWeight weight, bool italic, std::optional<double> leading = {}) {
    const double validated = validPointSize(pointSize);
    const FontStorageKey key{
        normalizedDoubleBits(validated),
        weight,
        italic,
        leading.has_value(),
        leading ? normalizedDoubleBits(*leading) : 0,
    };
    static std::unordered_map<FontStorageKey, std::shared_ptr<const Font::Storage>, FontStorageKeyHash> cache;
    if (const auto found = cache.find(key); found != cache.end()) {
        return found->second;
    }
    if (cache.size() >= 256) {
        cache.clear();
    }
    auto storage = std::make_shared<Font::Storage>();
    storage->pointSize = validated;
    storage->weight = weight;
    storage->italic = italic;
    storage->leading = leading;
    cache.emplace(key, storage);
    return storage;
}
} // namespace

std::string Font::Storage::shorthand() const {
    char size[32];
    std::snprintf(size, sizeof(size), "%.4fpx", pointSize);
    return std::string(italic ? "italic " : "") + std::to_string(cssWeight(weight)) + " " + size +
           " system-ui, -apple-system, BlinkMacSystemFont, \"Segoe UI\", Roboto, \"Helvetica Neue\", "
           "sans-serif";
}

Font::Font() : Font(system(17)) {}

Font::Font(std::shared_ptr<const Storage> storage) : storage_(std::move(storage)) {}

Font Font::system(double pointSize, FontWeight weight) {
    return Font(makeStorage(pointSize, weight, false));
}

std::optional<Font> Font::named(std::string_view, double pointSize) {
    validPointSize(pointSize);
    return std::nullopt;
}

Font Font::withSize(double pointSize) const {
    return Font(makeStorage(pointSize, storage_->weight, storage_->italic));
}

Font Font::withWeight(FontWeight weight) const {
    return Font(makeStorage(storage_->pointSize, weight, storage_->italic, storage_->leading));
}

Font Font::withItalic() const {
    return Font(makeStorage(storage_->pointSize, storage_->weight, true, storage_->leading));
}

Font Font::withLeading(double leading) const {
    if (!std::isfinite(leading)) {
        throw std::invalid_argument("A font's leading must be finite");
    }
    return Font(makeStorage(storage_->pointSize, storage_->weight, storage_->italic, leading));
}

double Font::pointSize() const {
    return storage_->pointSize;
}

FontWeight Font::weight() const {
    return storage_->weight;
}

bool Font::isItalic() const {
    return storage_->italic;
}

std::string Font::familyName() const {
    return "system-ui";
}

std::string Font::postScriptName() const {
    return {};
}

double Font::ascender() const {
    return storage_->fontMetrics().ascent;
}

double Font::descender() const {
    return -storage_->fontMetrics().descent;
}

double Font::leading() const {
    return storage_->leading.value_or(0);
}

double Font::capHeight() const {
    return storage_->fontMetrics().capHeight;
}

double Font::xHeight() const {
    return storage_->fontMetrics().xHeight;
}

double Font::lineHeight() const {
    return ascender() - descender();
}

bool Font::operator==(const Font &other) const {
    return storage_->pointSize == other.storage_->pointSize && storage_->weight == other.storage_->weight &&
           storage_->italic == other.storage_->italic && storage_->leading == other.storage_->leading;
}

const void *Font::platformFont() const {
    return storage_.get();
}
} // namespace typeset
