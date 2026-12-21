//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/Font.h"
#include "Typeset/Platform/Android/AndroidFont.h"
#include "Typeset/Source/Validation.h"
#include <cmath>
#include <stdexcept>

namespace typeset {

namespace {

double validPointSize(double pointSize) {
    if (!std::isfinite(pointSize) || pointSize <= 0 || pointSize > 16384) {
        throw std::invalid_argument("A font size must be finite, positive and at most 16384 points");
    }
    return pointSize;
}

std::shared_ptr<Font::Storage> makeStorage(
    std::string family, double pointSize, FontWeight weight, bool italic, std::optional<double> leading = {}
) {
    auto storage = std::make_shared<Font::Storage>();
    storage->family = std::move(family);
    storage->pointSize = validPointSize(pointSize);
    storage->weight = weight;
    storage->italic = italic;
    storage->leading = leading;
    return storage;
}

} // namespace

Font::Font() : Font(system(17)) {}

Font::Font(std::shared_ptr<const Storage> storage) : storage_(std::move(storage)) {}

Font Font::system(double pointSize, FontWeight weight) {
    return Font(makeStorage({}, pointSize, weight, false));
}

std::optional<Font> Font::named(std::string_view postScriptName, double pointSize) {
    validPointSize(pointSize);
    if (postScriptName.empty()) {
        return std::nullopt;
    }
    std::string name(postScriptName);
    if (!detail::android::hasNamedFont(name)) {
        return std::nullopt;
    }
    return Font(makeStorage(std::move(name), pointSize, FontWeight::Regular, false));
}

Font Font::withSize(double pointSize) const {
    return Font(makeStorage(storage_->family, pointSize, storage_->weight, storage_->italic));
}

Font Font::withWeight(FontWeight weight) const {
    return Font(
        makeStorage(storage_->family, storage_->pointSize, weight, storage_->italic, storage_->leading)
    );
}

Font Font::withItalic() const {
    return Font(
        makeStorage(storage_->family, storage_->pointSize, storage_->weight, true, storage_->leading)
    );
}

Font Font::withLeading(double leading) const {
    if (!std::isfinite(leading)) {
        throw std::invalid_argument("A font's leading must be finite");
    }
    return Font(
        makeStorage(storage_->family, storage_->pointSize, storage_->weight, storage_->italic, leading)
    );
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
    return storage_->family.empty() ? std::string("sans-serif") : storage_->family;
}

std::string Font::postScriptName() const {
    return storage_->family;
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
    return storage_->family == other.storage_->family && storage_->pointSize == other.storage_->pointSize &&
           storage_->weight == other.storage_->weight && storage_->italic == other.storage_->italic &&
           storage_->leading == other.storage_->leading;
}

const void *Font::platformFont() const {
    return storage_.get();
}

} // namespace typeset
