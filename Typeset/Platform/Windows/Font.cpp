//
//  Font.cpp
//  Windows fonts: the system UI face (Segoe UI) and installed families, resolved through DirectWrite.
//

#include "Typeset/Font.h"
#include "Typeset/Platform/Windows/WinFont.h"
#include "Typeset/Source/Validation.h"
#include <bit>
#include <stdexcept>
#include <unordered_map>

namespace typeset {
namespace {
double validPointSize(double pointSize) {
    if (!std::isfinite(pointSize) || pointSize <= 0 || pointSize > 16384) {
        throw std::invalid_argument("A font size must be finite, positive and at most 16384 points");
    }
    return pointSize;
}

uint64_t normalizedDoubleBits(double value) {
    return std::bit_cast<uint64_t>(value == 0.0 ? 0.0 : value);
}

struct FontStorageKey {
    std::string family;
    bool isSystem = true;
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
        for (const char character : key.family) {
            mix(static_cast<unsigned char>(character));
        }
        mix(key.isSystem ? 1 : 0);
        mix(key.pointSizeBits);
        mix(static_cast<uint64_t>(key.weight));
        mix(key.italic ? 1 : 0);
        mix(key.hasLeading ? 1 : 0);
        mix(key.leadingBits);
        return static_cast<size_t>(hash);
    }
};

std::shared_ptr<const Font::Storage> makeStorage(
    double pointSize, FontWeight weight, bool italic, std::optional<double> leading,
    const std::string &family, bool isSystem
) {
    const double validated = validPointSize(pointSize);
    const FontStorageKey key{
        family,
        isSystem,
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
    storage->family = family;
    storage->isSystem = isSystem;
    cache.emplace(key, storage);
    return storage;
}

std::shared_ptr<const Font::Storage> makeStorage(double pointSize, FontWeight weight, bool italic) {
    return makeStorage(pointSize, weight, italic, std::nullopt, {}, true);
}
} // namespace

Font::Font() : Font(system(17)) {}

Font::Font(std::shared_ptr<const Storage> storage) : storage_(std::move(storage)) {}

Font Font::system(double pointSize, FontWeight weight) {
    return Font(makeStorage(pointSize, weight, false));
}

std::optional<Font> Font::named(std::string_view postScriptName, double pointSize) {
    validPointSize(pointSize);
    const std::string name(postScriptName);
    if (name.empty() || !detail::wintext::findFamily(name)) {
        return std::nullopt;
    }
    return Font(makeStorage(pointSize, FontWeight::Regular, false, std::nullopt, name, false));
}

Font Font::withSize(double pointSize) const {
    return Font(makeStorage(
        pointSize, storage_->weight, storage_->italic, std::nullopt, storage_->family, storage_->isSystem
    ));
}

Font Font::withWeight(FontWeight weight) const {
    return Font(makeStorage(
        storage_->pointSize, weight, storage_->italic, storage_->leading, storage_->family, storage_->isSystem
    ));
}

Font Font::withItalic() const {
    return Font(makeStorage(
        storage_->pointSize, storage_->weight, true, storage_->leading, storage_->family, storage_->isSystem
    ));
}

Font Font::withLeading(double leading) const {
    if (!std::isfinite(leading)) {
        throw std::invalid_argument("A font's leading must be finite");
    }
    return Font(makeStorage(
        storage_->pointSize, storage_->weight, storage_->italic, leading, storage_->family, storage_->isSystem
    ));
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
    return storage_->isSystem ? "Segoe UI" : storage_->family;
}

std::string Font::postScriptName() const {
    return familyName();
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
    return storage_->isSystem == other.storage_->isSystem && storage_->family == other.storage_->family &&
           storage_->pointSize == other.storage_->pointSize && storage_->weight == other.storage_->weight &&
           storage_->italic == other.storage_->italic && storage_->leading == other.storage_->leading;
}

const void *Font::platformFont() const {
    return storage_.get();
}
} // namespace typeset
