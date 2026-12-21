//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/ImageView/ImageView.h"
#include "Source/Views/ImageView/Internal/ImageContentLayout.h"

namespace uiui {
ImageView::ImageView(std::shared_ptr<const Image> image) {
    setUserInteractionEnabled(false);
    setImage(std::move(image));
}

ImageView::~ImageView() = default;

const std::shared_ptr<const Image> &ImageView::image() const {
    return image_;
}

void ImageView::setImage(std::shared_ptr<const Image> image) {
    if (image_ == image) {
        return;
    }
    image_ = std::move(image);
    updateState();
    setNeedsLayout();
}

ipr::Size ImageView::sizeThatFits(ipr::Size) const {
    return image_ ? image_->size() : ipr::Size{};
}

void ImageView::setContentGravity(ipr::ContentGravity gravity) {
    if (layer()->setContentGravity(gravity)) {
        updateState();
    }
}

// Template and symbol images are drawn again in the new tint. Template images (Image::rendersAsTemplate)
// draw in View::tintColor; dynamic tint colors, including an image's own, resolve with the view's traits.
void ImageView::tintColorDidChange() {
    View::tintColorDidChange();
    if (image_ && (image_->rendersAsTemplate() || image_->isSymbolImage())) {
        updateState();
    }
}

void ImageView::setBounds(ipr::Rect bounds) {
    setViewGeometry(bounds, ViewGeometryMetric::Bounds);
}

void ImageView::setFrame(ipr::Rect frame) {
    setViewGeometry(frame, ViewGeometryMetric::Frame);
}

void ImageView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (image_ && (previous.hasDifferentColorAppearance(traitCollection()) ||
                   previous.displayScale != traitCollection().displayScale)) {
        updateState();
    }
}

// A size change updates the state, which lays the image out again for the new size.
void ImageView::setViewGeometry(ipr::Rect rect, ViewGeometryMetric metric) {
    const auto previous = bounds().size;
    if (metric == ViewGeometryMetric::Frame) {
        View::setFrame(rect);
    } else {
        View::setBounds(rect);
    }
    const auto size = bounds().size;
    if (size.width != previous.width || size.height != previous.height) {
        updateState();
    }
}

void ImageView::updateState() {
    invalidateImageLayouts();
    setContentEffects(effectiveContentEffects(image_));
    setImageViewContents(currentImage());
}

bool ImageView::imageSupportsMaterials(const std::shared_ptr<const Image> &image) const {
    return image && image->rendersAsTemplate();
}

std::vector<VibrancyEffect>
ImageView::effectiveContentEffects(const std::shared_ptr<const Image> &image) const {
    if (shouldRenderWithMonochromatic() && imageSupportsMaterials(image)) {
        if (const auto effect = monochromaticContentEffect()) {
            return {*effect};
        }
        return {};
    }
    if (traitCollection().userInterfaceRenderingMode == UserInterfaceRenderingMode::Materials &&
        shouldAdaptToMaterials() && imageSupportsMaterials(image)) {
        if (const auto material = tintColor().resolvedMaterial(traitCollection())) {
            return {*material};
        }
    }
    return {};
}

bool ImageView::autoApplyMonochromaticVCM() const {
    return false;
}

// Updates the state when the current image supports materials.
void ImageView::monochromaticTreatmentStateDidChange() {
    if (imageSupportsMaterials(image_)) {
        updateState();
    }
}

void ImageView::invalidateImageLayouts() {
    layoutImage_.reset();
    layout_.reset();
}

// The image the view displays: a template image in the tint color, resolved for the view's traits.
// UIImageView multiplies template contents by the tint color on the layer; UiUi draws the tint
// into the image's pixels, which gives the same premultiplied colors.
std::shared_ptr<const Image> ImageView::currentImage() const {
    // Under content effects a template draws in the effect's white tint.
    const auto tint = contentEffectTintColor().value_or(tintColor());
    auto displayed = image_ && image_->rendersAsTemplate()
                         ? image_->withTintColor(tint.resolvedColor(traitCollection()))
                         : image_;
    return displayed ? displayed->withTraitCollection(traitCollection()) : nullptr;
}

void ImageView::setImageViewContents(const std::shared_ptr<const Image> &image) {
    const auto gravity = layer()->contentGravity();
    // Content modes from Center on place the image at its own size and need no bounds.
    const bool positional = gravity != ipr::ContentGravity::Resize &&
                            gravity != ipr::ContentGravity::ResizeAspect &&
                            gravity != ipr::ContentGravity::ResizeAspectFill;
    const auto imageSize = image ? image->size() : ipr::Size{};
    const auto size = bounds().size;
    const bool hasImage = imageSize.width > 0 && imageSize.height > 0;
    const bool hasBounds = size.width > 0 && size.height > 0;
    if (!hasImage || (!positional && !hasBounds)) {
        layer()->setContent(nullptr);
        return;
    }
    const auto &layout = layoutForImage(image, size);
    if (layout.hasContents()) {
        applyImageLayout(layout);
    } else {
        layer()->setContent(nullptr);
    }
}

const detail::ImageContentLayout &
ImageView::layoutForImage(const std::shared_ptr<const Image> &image, ipr::Size size) {
    if (!layout_ || layoutImage_ != image) {
        layout_ = std::make_unique<detail::ImageContentLayout>(detail::ImageContentLayout::layoutForSource(
            image, layer()->contentGravity(), preferredContentScaleFactor(), size
        ));
        layoutImage_ = image;
    }
    return *layout_;
}

void ImageView::applyImageLayout(const detail::ImageContentLayout &layout) {
    layer()->setContent(layout.contents());
    layer()->setContentTransform(layout.contentsTransform());
    // Pixel alignment of symbol contents is off in this UIKit build (the once block's flag), so
    // the layer antialiases its edges exactly when the image is a symbol.
    const auto image = currentImage();
    setLayerAllowsEdgeAntialiasing(image && image->isSymbolImage());
}

void ImageView::setLayerAllowsEdgeAntialiasing(bool allows) {
    if (layer()->allowsEdgeAntialiasing() != layerAllowsEdgeAntialiasing_) {
        edgeAntialiasingSetExternally_ = true;
    }
    layerAllowsEdgeAntialiasing_ = allows;
    if (!edgeAntialiasingSetExternally_) {
        layer()->setAllowsEdgeAntialiasing(allows);
    }
}

// The trait collection's display scale. With the display scale unspecified the layout uses the image's own
// scale.
double ImageView::preferredContentScaleFactor() const {
    return traitCollection().displayScale;
}
} // namespace uiui
