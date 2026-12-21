//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace uiui::detail {
// One weight and size class of a symbol: layered outlines and metrics, in points per point of
// symbol size, y up. Layer coordinates are relative to the alignment rect's origin.
struct VectorGlyph {
    enum class Verb : uint8_t { Move, Line, Quad, Cubic, Close };
    enum class Operation : uint8_t { Fill, Clear };
    enum class FillRule : uint8_t { NonZero, EvenOdd };

    struct Layer {
        Operation operation = Operation::Fill;
        FillRule fillRule = FillRule::NonZero;
        std::vector<Verb> verbs;
        // x, y pairs.
        std::vector<float> points;
    };

    double contentWidth = 0;
    double contentHeight = 0;
    double alignmentX = 0;
    double alignmentY = 0;
    double alignmentWidth = 0;
    double alignmentHeight = 0;
    // From the bottom of the alignment rect.
    double baselineOffset = 0;
    std::vector<Layer> layers;
};

// Weight 1 (ultra light) to 9 (black); size class 1 (small) to 3 (large).
struct VectorGlyphVariant {
    int weight;
    int sizeClass;
};

struct ImageVariant {
    size_t index;
    double scale;
    std::span<const uint8_t> data;
};

// Reads the UiUi resource archive format written by script/resources/build_resources.py. The
// whole structure is validated on load; an archive that fails any check is rejected.
class ResourceArchive {
    public:
    static std::shared_ptr<const ResourceArchive> fromData(std::vector<uint8_t> data);
    // `data` must outlive the archive (static storage).
    static std::shared_ptr<const ResourceArchive> fromStaticData(std::span<const uint8_t> data);

    size_t entryCount() const;
    // Scale variants of a named bitmap, in ascending scale.
    std::vector<ImageVariant> imageVariants(std::string_view name) const;
    bool containsVectorGlyph(std::string_view name) const;
    // The exact variant, else the nearest weight in the size class (the heavier one on a tie).
    std::shared_ptr<const VectorGlyph> vectorGlyph(std::string_view name, VectorGlyphVariant variant) const;

    private:
    struct Entry {
        std::string_view name;
        uint8_t kind;
        uint8_t weight;
        uint8_t sizeClass;
        float scale;
        std::span<const uint8_t> payload;
    };

    ResourceArchive() = default;
    bool load();
    std::span<const Entry> entriesNamed(std::string_view name) const;

    std::vector<uint8_t> storage_;
    std::span<const uint8_t> data_;
    std::vector<Entry> entries_;
};
} // namespace uiui::detail
