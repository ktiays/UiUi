//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Resources/Internal/ResourceArchive.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <tuple>

namespace uiui::detail {
namespace {
static_assert(
    std::endian::native == std::endian::little, "Resource archives are read in place as little-endian"
);

constexpr char magic[4] = {'U', 'I', 'R', 'S'};
constexpr uint16_t formatVersion = 1;
constexpr size_t headerSize = 24;
constexpr size_t entrySize = 24;
constexpr size_t glyphHeaderSize = 32;
constexpr size_t layerHeaderSize = 12;
constexpr uint8_t imageKind = 1;
constexpr uint8_t vectorGlyphKind = 2;

template <class T> T read(std::span<const uint8_t> data, size_t offset) {
    T value;
    std::memcpy(&value, data.data() + offset, sizeof(T));
    return value;
}

bool fits(size_t size, uint64_t offset, uint64_t length) {
    return offset <= size && length <= size - offset;
}

size_t pointCount(VectorGlyph::Verb verb) {
    switch (verb) {
        case VectorGlyph::Verb::Move:
        case VectorGlyph::Verb::Line:
            return 1;
        case VectorGlyph::Verb::Quad:
            return 2;
        case VectorGlyph::Verb::Cubic:
            return 3;
        case VectorGlyph::Verb::Close:
            return 0;
    }
    return 0;
}

// Validates a vector glyph payload; fills `glyph` when it is non-null.
bool parseGlyph(std::span<const uint8_t> payload, VectorGlyph *glyph) {
    if (payload.size() < glyphHeaderSize) {
        return false;
    }
    float metrics[7];
    for (size_t index = 0; index < 7; ++index) {
        metrics[index] = read<float>(payload, index * 4);
        if (!std::isfinite(metrics[index])) {
            return false;
        }
    }
    if (!(metrics[0] > 0) || !(metrics[1] > 0) || metrics[4] < 0 || metrics[5] < 0) {
        return false;
    }
    const uint32_t layerCount = read<uint32_t>(payload, 28);
    if (layerCount == 0) {
        return false;
    }
    if (glyph) {
        glyph->contentWidth = metrics[0];
        glyph->contentHeight = metrics[1];
        glyph->alignmentX = metrics[2];
        glyph->alignmentY = metrics[3];
        glyph->alignmentWidth = metrics[4];
        glyph->alignmentHeight = metrics[5];
        glyph->baselineOffset = metrics[6];
        glyph->layers.reserve(layerCount);
    }
    size_t offset = glyphHeaderSize;
    for (uint32_t layerIndex = 0; layerIndex < layerCount; ++layerIndex) {
        if (!fits(payload.size(), offset, layerHeaderSize)) {
            return false;
        }
        const uint8_t operation = payload[offset];
        const uint8_t fillRule = payload[offset + 1];
        const uint32_t verbCount = read<uint32_t>(payload, offset + 4);
        const uint32_t points = read<uint32_t>(payload, offset + 8);
        offset += layerHeaderSize;
        const uint64_t verbBytes = (uint64_t(verbCount) + 3) / 4 * 4;
        if (operation > 1 || fillRule > 1 || verbCount == 0 || !fits(payload.size(), offset, verbBytes) ||
            !fits(payload.size(), offset + verbBytes, uint64_t(points) * 8)) {
            return false;
        }
        size_t expectedPoints = 0;
        for (uint32_t index = 0; index < verbCount; ++index) {
            const uint8_t verb = payload[offset + index];
            if (verb > static_cast<uint8_t>(VectorGlyph::Verb::Close) ||
                (index == 0 && verb != static_cast<uint8_t>(VectorGlyph::Verb::Move))) {
                return false;
            }
            expectedPoints += pointCount(static_cast<VectorGlyph::Verb>(verb));
        }
        if (expectedPoints != points) {
            return false;
        }
        const size_t pointsOffset = offset + static_cast<size_t>(verbBytes);
        for (uint32_t index = 0; index < points * 2; ++index) {
            if (!std::isfinite(read<float>(payload, pointsOffset + index * 4))) {
                return false;
            }
        }
        if (glyph) {
            VectorGlyph::Layer layer;
            layer.operation = static_cast<VectorGlyph::Operation>(operation);
            layer.fillRule = static_cast<VectorGlyph::FillRule>(fillRule);
            layer.verbs.resize(verbCount);
            std::memcpy(layer.verbs.data(), payload.data() + offset, verbCount);
            layer.points.resize(size_t(points) * 2);
            std::memcpy(layer.points.data(), payload.data() + pointsOffset, layer.points.size() * 4);
            glyph->layers.push_back(std::move(layer));
        }
        offset = pointsOffset + size_t(points) * 8;
    }
    return offset == payload.size();
}

auto entryKey(std::string_view name, uint8_t kind, uint8_t weight, uint8_t sizeClass, float scale) {
    return std::make_tuple(name, kind, weight, sizeClass, scale);
}
} // namespace

std::shared_ptr<const ResourceArchive> ResourceArchive::fromData(std::vector<uint8_t> data) {
    std::shared_ptr<ResourceArchive> archive(new ResourceArchive);
    archive->storage_ = std::move(data);
    archive->data_ = archive->storage_;
    return archive->load() ? archive : nullptr;
}

std::shared_ptr<const ResourceArchive> ResourceArchive::fromStaticData(std::span<const uint8_t> data) {
    std::shared_ptr<ResourceArchive> archive(new ResourceArchive);
    archive->data_ = data;
    return archive->load() ? archive : nullptr;
}

bool ResourceArchive::load() {
    const auto size = data_.size();
    if (size < headerSize || std::memcmp(data_.data(), magic, 4) != 0 ||
        read<uint16_t>(data_, 4) != formatVersion) {
        return false;
    }
    const uint32_t count = read<uint32_t>(data_, 8);
    const uint32_t tableOffset = read<uint32_t>(data_, 12);
    const uint32_t stringsOffset = read<uint32_t>(data_, 16);
    const uint32_t stringsSize = read<uint32_t>(data_, 20);
    if (count == 0 || !fits(size, tableOffset, uint64_t(count) * entrySize) ||
        !fits(size, stringsOffset, stringsSize)) {
        return false;
    }
    const auto strings = data_.subspan(stringsOffset, stringsSize);
    entries_.reserve(count);
    for (uint32_t index = 0; index < count; ++index) {
        const size_t offset = tableOffset + size_t(index) * entrySize;
        const uint32_t nameOffset = read<uint32_t>(data_, offset);
        const uint32_t nameLength = read<uint32_t>(data_, offset + 4);
        Entry entry{};
        entry.kind = data_[offset + 8];
        entry.weight = data_[offset + 9];
        entry.sizeClass = data_[offset + 10];
        entry.scale = read<float>(data_, offset + 12);
        const uint32_t payloadOffset = read<uint32_t>(data_, offset + 16);
        const uint32_t payloadLength = read<uint32_t>(data_, offset + 20);
        if (nameLength == 0 || !fits(strings.size(), nameOffset, nameLength) || payloadLength == 0 ||
            !fits(size, payloadOffset, payloadLength)) {
            return false;
        }
        entry.name = {reinterpret_cast<const char *>(strings.data()) + nameOffset, nameLength};
        entry.payload = data_.subspan(payloadOffset, payloadLength);
        if (entry.kind == imageKind) {
            if (entry.weight != 0 || entry.sizeClass != 0 || !std::isfinite(entry.scale) ||
                !(entry.scale > 0)) {
                return false;
            }
        } else if (entry.kind == vectorGlyphKind) {
            if (entry.weight < 1 || entry.weight > 9 || entry.sizeClass < 1 || entry.sizeClass > 3 ||
                entry.scale != 0 || !parseGlyph(entry.payload, nullptr)) {
                return false;
            }
        } else {
            return false;
        }
        // Strictly ascending keys: lookups binary search and no identity appears twice.
        if (!entries_.empty()) {
            const auto &previous = entries_.back();
            if (entryKey(previous.name, previous.kind, previous.weight, previous.sizeClass, previous.scale) >=
                entryKey(entry.name, entry.kind, entry.weight, entry.sizeClass, entry.scale)) {
                return false;
            }
        }
        entries_.push_back(entry);
    }
    return true;
}

size_t ResourceArchive::entryCount() const {
    return entries_.size();
}

std::span<const ResourceArchive::Entry> ResourceArchive::entriesNamed(std::string_view name) const {
    const auto range =
        std::equal_range(entries_.begin(), entries_.end(), name, [](const auto &left, const auto &right) {
            if constexpr (std::is_same_v<std::decay_t<decltype(left)>, Entry>) {
                return left.name < right;
            } else {
                return left < right.name;
            }
        });
    return {range.first, range.second};
}

std::vector<ImageVariant> ResourceArchive::imageVariants(std::string_view name) const {
    std::vector<ImageVariant> variants;
    for (const auto &entry : entriesNamed(name)) {
        if (entry.kind == imageKind) {
            variants.push_back({static_cast<size_t>(&entry - entries_.data()), entry.scale, entry.payload});
        }
    }
    return variants;
}

bool ResourceArchive::containsVectorGlyph(std::string_view name) const {
    const auto entries = entriesNamed(name);
    return std::any_of(entries.begin(), entries.end(), [](const auto &entry) {
        return entry.kind == vectorGlyphKind;
    });
}

std::shared_ptr<const VectorGlyph>
ResourceArchive::vectorGlyph(std::string_view name, VectorGlyphVariant variant) const {
    const Entry *best = nullptr;
    int bestDistance = 0;
    for (const auto &entry : entriesNamed(name)) {
        if (entry.kind != vectorGlyphKind || entry.sizeClass != variant.sizeClass) {
            continue;
        }
        const int distance = std::abs(entry.weight - variant.weight);
        // Entries ascend by weight, so on a tie the later, heavier entry wins.
        if (!best || distance <= bestDistance) {
            best = &entry;
            bestDistance = distance;
        }
    }
    if (!best) {
        return nullptr;
    }
    auto glyph = std::make_shared<VectorGlyph>();
    parseGlyph(best->payload, glyph.get());
    return glyph;
}
} // namespace uiui::detail
