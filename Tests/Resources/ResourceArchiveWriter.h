//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>

// Writes resource archives in the format of script/resources/build_resources.py, so tests can
// build small or deliberately damaged archives without the build's Python step.
namespace uiui::testing {
struct ArchiveLayer {
    uint8_t operation = 0;
    uint8_t fillRule = 0;
    // 0 move, 1 line, 2 quad, 3 cubic, 4 close.
    std::vector<uint8_t> verbs;
    std::vector<float> points;
};

struct ArchiveEntry {
    std::string name;
    uint8_t kind = 1;
    uint8_t weight = 0;
    uint8_t sizeClass = 0;
    float scale = 0;
    std::vector<uint8_t> payload;
};

inline ArchiveEntry archiveImage(std::string name, float scale, std::vector<uint8_t> data) {
    return {std::move(name), 1, 0, 0, scale, std::move(data)};
}

// Metrics are per point of symbol size: content width and height, alignment x, y, width,
// height and the baseline offset.
inline ArchiveEntry archiveGlyph(
    std::string name,
    uint8_t weight,
    uint8_t sizeClass,
    std::vector<float> metrics,
    std::vector<ArchiveLayer> layers
) {
    ArchiveEntry entry{std::move(name), 2, weight, sizeClass, 0, {}};
    const auto append = [&](const void *data, size_t size) {
        const auto *bytes = static_cast<const uint8_t *>(data);
        entry.payload.insert(entry.payload.end(), bytes, bytes + size);
    };
    append(metrics.data(), metrics.size() * 4);
    const uint32_t layerCount = static_cast<uint32_t>(layers.size());
    append(&layerCount, 4);
    for (const auto &layer : layers) {
        const uint8_t header[4] = {layer.operation, layer.fillRule, 0, 0};
        append(header, 4);
        const uint32_t verbCount = static_cast<uint32_t>(layer.verbs.size());
        const uint32_t pointCount = static_cast<uint32_t>(layer.points.size() / 2);
        append(&verbCount, 4);
        append(&pointCount, 4);
        append(layer.verbs.data(), layer.verbs.size());
        entry.payload.resize(entry.payload.size() + (4 - layer.verbs.size() % 4) % 4, 0);
        append(layer.points.data(), layer.points.size() * 4);
    }
    return entry;
}

// A closed rectangle path in glyph units.
inline ArchiveLayer archiveRectangle(float x, float y, float width, float height, uint8_t operation = 0) {
    return {operation, 0, {0, 1, 1, 1, 4}, {x, y, x + width, y, x + width, y + height, x, y + height}};
}

inline std::vector<uint8_t> writeArchive(std::vector<ArchiveEntry> entries, bool sort = true) {
    if (sort) {
        std::sort(entries.begin(), entries.end(), [](const auto &left, const auto &right) {
            return std::tie(left.name, left.kind, left.weight, left.sizeClass, left.scale) <
                   std::tie(right.name, right.kind, right.weight, right.sizeClass, right.scale);
        });
    }
    std::string strings;
    std::vector<uint32_t> nameOffsets;
    for (const auto &entry : entries) {
        nameOffsets.push_back(static_cast<uint32_t>(strings.size()));
        strings += entry.name;
    }
    const uint32_t tableOffset = 24;
    const uint32_t stringsOffset = tableOffset + 24 * static_cast<uint32_t>(entries.size());
    uint32_t dataOffset = stringsOffset + static_cast<uint32_t>(strings.size());
    dataOffset += (8 - dataOffset % 8) % 8;
    std::vector<uint8_t> archive(dataOffset, 0);
    const auto put = [&](size_t offset, const void *data, size_t size) {
        std::memcpy(archive.data() + offset, data, size);
    };
    put(0, "UIRS", 4);
    const uint16_t version = 1;
    put(4, &version, 2);
    const uint32_t header[] = {
        static_cast<uint32_t>(entries.size()),
        tableOffset,
        stringsOffset,
        static_cast<uint32_t>(strings.size())
    };
    put(8, header, sizeof(header));
    put(stringsOffset, strings.data(), strings.size());
    for (size_t index = 0; index < entries.size(); ++index) {
        const auto &entry = entries[index];
        const size_t offset = tableOffset + index * 24;
        const uint32_t name[] = {nameOffsets[index], static_cast<uint32_t>(entry.name.size())};
        put(offset, name, 8);
        const uint8_t key[] = {entry.kind, entry.weight, entry.sizeClass, 0};
        put(offset + 8, key, 4);
        put(offset + 12, &entry.scale, 4);
        const uint32_t payload[] = {
            static_cast<uint32_t>(archive.size()), static_cast<uint32_t>(entry.payload.size())
        };
        put(offset + 16, payload, 8);
        archive.insert(archive.end(), entry.payload.begin(), entry.payload.end());
        archive.resize(archive.size() + (8 - archive.size() % 8) % 8, 0);
    }
    return archive;
}
} // namespace uiui::testing
