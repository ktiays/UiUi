//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Colors/Color.h"
#include "UiUi/Images/ImageConfiguration.h"
#include "Scene/ImageContent.h"
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace uiui {
class ResourceBundle;

namespace detail {
struct SymbolImageDescription;
} // namespace detail

// How a view draws an image, as UIImage.RenderingMode. Automatic draws symbol images as
// templates and other images as they are.
enum class ImageRenderingMode { Automatic, AlwaysOriginal, AlwaysTemplate };

// Immutable image. Pixel dimensions and display scale are independent of view geometry.
class Image : public std::enable_shared_from_this<Image> {
    public:
    static std::shared_ptr<const Image> fromData(std::span<const uint8_t> data, double scale = 1);
    static std::shared_ptr<const Image> fromFile(const std::filesystem::path &path, double scale = 1);
    static std::shared_ptr<const Image>
    fromSource(std::shared_ptr<const ipr::ImageSource> source, double scale = 1);
    // A symbol or bitmap named in the bundle. Bitmaps select the variant for the configuration's
    // display scale; symbols resolve the whole configuration.
    static std::shared_ptr<const Image> named(
        std::string_view name,
        const ResourceBundle &bundle,
        const ImageSymbolConfiguration &configuration = {}
    );
    // A symbol from UiUi's system resources. Null when the resources are excluded or missing,
    // the name is unknown or the platform cannot rasterize vector glyphs.
    static std::shared_ptr<const Image>
    systemNamed(std::string_view name, const ImageSymbolConfiguration &configuration = {});

    ipr::Size size() const;
    ipr::Size pixelSize() const;
    double scale() const;
    const std::shared_ptr<const ipr::ImageSource> &source() const;
    // Each display owns its mutable content wrapper; decoded pixels remain shared.
    std::shared_ptr<ipr::ImageContent> makeContent() const;

    bool isSymbolImage() const;
    // The symbol's explicit configuration. Images with the same resolved glyph can share pixels
    // while preserving different overrides for subsequent display. Null for other images.
    const ImageSymbolConfiguration *symbolConfiguration() const;
    // Resolves the symbol again with `configuration`, or with it applied over the current one.
    // Other images return themselves.
    std::shared_ptr<const Image> withConfiguration(const ImageSymbolConfiguration &configuration) const;
    std::shared_ptr<const Image>
    applyingSymbolConfiguration(const ImageSymbolConfiguration &configuration) const;

    ImageRenderingMode renderingMode() const;
    std::shared_ptr<const Image> withRenderingMode(ImageRenderingMode mode) const;
    // True when a view tints the image: AlwaysTemplate, or Automatic on an untinted symbol.
    bool rendersAsTemplate() const;
    // A copy whose coverage is drawn in `color`. The tint is applied when the image source
    // rasterizes, not per frame. A dynamic color draws its light appearance until the image is
    // resolved with withTraitCollection; image views and buttons do so with their own traits.
    std::shared_ptr<const Image>
    withTintColor(Color color, ImageRenderingMode mode = ImageRenderingMode::AlwaysOriginal) const;

    // The image to display with `traits`: a dynamic tint color resolved for them. Images without
    // a dynamic tint return themselves.
    std::shared_ptr<const Image> withTraitCollection(const TraitCollection &traits) const;

    // The image drawn mirrored left to right (UIImageOrientationUpMirrored); flipping a flipped image
    // restores it. Tinting, configuring and resolving the image keep the orientation.
    std::shared_ptr<const Image> withHorizontallyFlippedOrientation() const;

    bool isHorizontallyFlipped() const {
        return horizontallyFlipped_;
    }

    // The text baseline measured from the image's bottom edge; symbols carry one.
    bool hasBaseline() const;
    double baselineOffsetFromBottom() const;

    private:
    friend struct detail::SymbolImageDescription;
    Image(std::shared_ptr<const ipr::ImageSource> source, double scale);
    std::shared_ptr<const Image> copyWithRenderingMode(ImageRenderingMode mode) const;

    // The untinted image and dynamic color withTintColor was given.
    struct DynamicTint {
        std::shared_ptr<const Image> image;
        Color color;
    };

    std::shared_ptr<const ipr::ImageSource> source_;
    double scale_;
    ImageRenderingMode renderingMode_ = ImageRenderingMode::Automatic;
    std::shared_ptr<const detail::SymbolImageDescription> symbol_;
    std::optional<double> baselineOffset_;
    std::shared_ptr<const DynamicTint> dynamicTint_;
    bool horizontallyFlipped_ = false;
};
} // namespace uiui
