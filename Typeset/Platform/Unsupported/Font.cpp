//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/Font.h"
#include "Typeset/Source/Validation.h"
#include <stdexcept>

// A build without a platform typesetter. Fonts keep their description and report proportional
// metrics so callers can lay out geometry; TextLayout reports itself unsupported.
namespace typeset {
struct Font::Storage {
    double pointSize = 17;
    FontWeight weight = FontWeight::Regular;
    bool italic = false;
    std::optional<double> leading;
};

namespace {
double validPointSize(double pointSize) {
    if (!std::isfinite(pointSize) || pointSize <= 0 || pointSize > 16384) {
        throw std::invalid_argument("A font size must be finite, positive and at most 16384 points");
    }
    return pointSize;
}
} // namespace

Font::Font() : Font(system(17)) {}

Font::Font(std::shared_ptr<const Storage> storage) : storage_(std::move(storage)) {}

Font Font::system(double pointSize, FontWeight weight) {
    return Font(std::make_shared<Storage>(Storage{validPointSize(pointSize), weight, false}));
}

std::optional<Font> Font::named(std::string_view, double pointSize) {
    validPointSize(pointSize);
    return std::nullopt;
}

Font Font::withSize(double pointSize) const {
    return Font(
        std::make_shared<Storage>(Storage{validPointSize(pointSize), storage_->weight, storage_->italic})
    );
}

Font Font::withWeight(FontWeight weight) const {
    return Font(
        std::make_shared<Storage>(Storage{storage_->pointSize, weight, storage_->italic, storage_->leading})
    );
}

Font Font::withItalic() const {
    return Font(
        std::make_shared<Storage>(Storage{storage_->pointSize, storage_->weight, true, storage_->leading})
    );
}

Font Font::withLeading(double leading) const {
    if (!std::isfinite(leading)) {
        throw std::invalid_argument("A font's leading must be finite");
    }
    return Font(
        std::make_shared<Storage>(Storage{storage_->pointSize, storage_->weight, storage_->italic, leading})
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
    return {};
}

std::string Font::postScriptName() const {
    return {};
}

double Font::ascender() const {
    return storage_->pointSize * 0.95;
}

double Font::descender() const {
    return -storage_->pointSize * 0.25;
}

double Font::leading() const {
    return storage_->leading.value_or(0);
}

double Font::capHeight() const {
    return storage_->pointSize * 0.7;
}

double Font::xHeight() const {
    return storage_->pointSize * 0.5;
}

double Font::lineHeight() const {
    return ascender() - descender();
}

bool Font::operator==(const Font &other) const {
    return storage_->pointSize == other.storage_->pointSize && storage_->weight == other.storage_->weight &&
           storage_->italic == other.storage_->italic && storage_->leading == other.storage_->leading;
}

const void *Font::platformFont() const {
    return nullptr;
}
} // namespace typeset
