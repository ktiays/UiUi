//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/ImageView/Internal/ImageContentLayout.h"
#include "Source/Images/Internal/VectorGlyphImageSource.h"
#include <cmath>
#include <limits>

namespace uiui::detail {
namespace {
struct EdgeInsets {
    double top = 0;
    double left = 0;
    double bottom = 0;
    double right = 0;

    bool isZero() const {
        return top == 0 && left == 0 && bottom == 0 && right == 0;
    }
};

struct ImageContentDescription {
    ipr::Size size;
    double scale = 1;
    EdgeInsets contentInsets;
    std::shared_ptr<const VectorGlyphImageSource> vectorGlyph;
};

ImageContentDescription describeContent(const Image &image) {
    ImageContentDescription description;
    description.scale = image.scale();
    // Only symbol images can scale to the target resolution.
    description.vectorGlyph = std::dynamic_pointer_cast<const VectorGlyphImageSource>(image.source());
    if (!description.vectorGlyph) {
        description.size = image.size();
        return description;
    }
    const auto content = description.vectorGlyph->contentPixelSize();
    const auto insets = description.vectorGlyph->contentInsets();
    const double scale = description.scale;
    description.size = {content.width / scale, content.height / scale};
    description.contentInsets = {
        insets.top / scale, insets.left / scale, insets.bottom / scale, insets.right / scale
    };
    return description;
}

// UIRoundToScale and UISizeRoundToScale.
double roundToScale(double value, double scale) {
    return scale == 1 ? std::round(value) : std::round(value * scale) / scale;
}

ipr::Size sizeRoundToScale(ipr::Size size, double scale) {
    return {roundToScale(size.width, scale), roundToScale(size.height, scale)};
}

// CGAffineTransformConcat: `first` applies first, then `second`.
ipr::AffineTransform concat(const ipr::AffineTransform &first, const ipr::AffineTransform &second) {
    return {
        first.a * second.a + first.b * second.c,
        first.a * second.b + first.b * second.d,
        first.c * second.a + first.d * second.c,
        first.c * second.b + first.d * second.d,
        first.tx * second.a + first.ty * second.c + second.tx,
        first.tx * second.b + first.ty * second.d + second.ty,
    };
}

ipr::AffineTransform invert(const ipr::AffineTransform &t) {
    const double determinant = t.a * t.d - t.b * t.c;
    if (determinant == 0) {
        return t;
    }
    return {
        t.d / determinant,
        -t.b / determinant,
        -t.c / determinant,
        t.a / determinant,
        (t.c * t.ty - t.d * t.tx) / determinant,
        (t.b * t.tx - t.a * t.ty) / determinant,
    };
}

ipr::AffineTransform makeTranslation(double tx, double ty) {
    return {1, 0, 0, 1, tx, ty};
}

ipr::AffineTransform makeScale(double sx, double sy) {
    return {sx, 0, 0, sy, 0, 0};
}

// CGRectApplyAffineTransform: the bounding box of the transformed rectangle.
ipr::Rect applyTransform(ipr::Rect rect, const ipr::AffineTransform &t) {
    const double xs[] = {rect.origin.x, rect.origin.x + rect.size.width};
    const double ys[] = {rect.origin.y, rect.origin.y + rect.size.height};
    double minX = INFINITY;
    double minY = INFINITY;
    double maxX = -INFINITY;
    double maxY = -INFINITY;
    for (const double x : xs) {
        for (const double y : ys) {
            const double px = t.a * x + t.c * y + t.tx;
            const double py = t.b * x + t.d * y + t.ty;
            minX = std::min(minX, px);
            minY = std::min(minY, py);
            maxX = std::max(maxX, px);
            maxY = std::max(maxY, py);
        }
    }
    return {minX, minY, maxX - minX, maxY - minY};
}

// UIViewContentMode's ordering, which the layout compares against: modes up to Redraw (3) fit
// the image into the bounds and draw it again at the fitted size.
bool fitsToBounds(ipr::ContentGravity gravity) {
    return gravity == ipr::ContentGravity::Resize || gravity == ipr::ContentGravity::ResizeAspect ||
           gravity == ipr::ContentGravity::ResizeAspectFill;
}

// LayerContentModeTransform: maps an image of `size` into `bounds` for a content mode, in UIKit's top-left
// coordinates.
ipr::AffineTransform
layerContentModeTransform(ipr::ContentGravity gravity, ipr::Rect bounds, ipr::Size size) {
    ipr::AffineTransform t;
    const double x = bounds.origin.x;
    const double y = bounds.origin.y;
    const double width = bounds.size.width;
    const double height = bounds.size.height;
    switch (gravity) {
        case ipr::ContentGravity::Resize:
            t.tx = x;
            t.ty = y;
            if (width != size.width) {
                t.a = width / size.width;
            }
            if (height != size.height) {
                t.d = height / size.height;
            }
            return t;
        case ipr::ContentGravity::ResizeAspect:
        case ipr::ContentGravity::ResizeAspectFill: {
            const double sx = width / size.width;
            const double sy = height / size.height;
            const double scale =
                gravity == ipr::ContentGravity::ResizeAspect ? (sx >= sy ? sy : sx) : (sx < sy ? sy : sx);
            t.a = scale;
            t.d = scale;
            t.tx = x + (width - size.width * scale) * 0.5;
            t.ty = y + (height - size.height * scale) * 0.5;
            return t;
        }
        case ipr::ContentGravity::Center:
        case ipr::ContentGravity::Top:
        case ipr::ContentGravity::Bottom:
            t.tx = x + width * 0.5 - size.width * 0.5;
            break;
        case ipr::ContentGravity::Left:
        case ipr::ContentGravity::TopLeft:
        case ipr::ContentGravity::BottomLeft:
            t.tx = x;
            break;
        case ipr::ContentGravity::Right:
        case ipr::ContentGravity::TopRight:
        case ipr::ContentGravity::BottomRight:
            t.tx = x + width - size.width;
            break;
    }
    switch (gravity) {
        case ipr::ContentGravity::Center:
        case ipr::ContentGravity::Left:
        case ipr::ContentGravity::Right:
            t.ty = y + height * 0.5 - size.height * 0.5;
            break;
        case ipr::ContentGravity::Top:
        case ipr::ContentGravity::TopLeft:
        case ipr::ContentGravity::TopRight:
            t.ty = y;
            break;
        case ipr::ContentGravity::Bottom:
        case ipr::ContentGravity::BottomLeft:
        case ipr::ContentGravity::BottomRight:
            t.ty = y + height - size.height;
            break;
        default:
            break;
    }
    return t;
}

ipr::AffineTransform contentsTransformForUpOrientation(
    const ImageContentDescription &content,
    ipr::ContentGravity gravity,
    ipr::Rect bounds,
    ipr::Size fullSize,
    double scale,
    bool scalesToTargetResolution,
    ipr::Size &renderSize
) {
    ipr::AffineTransform transform;
    const bool hasInsets = !content.contentInsets.isZero();
    if (hasInsets) {
        transform = concat(transform, makeTranslation(content.contentInsets.left, content.contentInsets.top));
    }
    transform = concat(transform, layerContentModeTransform(gravity, bounds, fullSize));
    const ipr::Rect contentRect{0, 0, content.size.width, content.size.height};
    const auto displayed = applyTransform(contentRect, transform);
    const double width = roundToScale(displayed.size.width, scale);
    const double height = roundToScale(displayed.size.height, scale);
    if (fitsToBounds(gravity) && scalesToTargetResolution) {
        renderSize = {width, height};
    }
    if (hasInsets) {
        const double midX = displayed.origin.x + displayed.size.width * 0.5;
        const double midY = displayed.origin.y + displayed.size.height * 0.5;
        transform = concat(transform, makeTranslation(-midX, -midY));
        transform =
            concat(transform, makeScale(width / displayed.size.width, height / displayed.size.height));
        transform = concat(transform, makeTranslation(midX, midY));
        const auto origin = applyTransform(contentRect, transform).origin;
        transform = concat(
            transform,
            makeTranslation(
                roundToScale(origin.x, scale) - origin.x, roundToScale(origin.y, scale) - origin.y
            )
        );
    }
    return concat(invert(layerContentModeTransform(gravity, bounds, content.size)), transform);
}
} // namespace

ImageContentLayout ImageContentLayout::layoutForSource(
    const std::shared_ptr<const Image> &source,
    ipr::ContentGravity gravity,
    double preferredScale,
    ipr::Size size
) {
    ImageContentLayout layout;
    if (!source) {
        return layout;
    }
    const auto content = describeContent(*source);
    double scale = preferredScale > 0 ? preferredScale : content.scale;
    layout.contentsScaleFactor_ = scale;
    layout.renderSize_ = content.size;
    auto bounds = sizeRoundToScale(size, scale);
    const bool hasBounds = bounds.width > 0 && bounds.height > 0;
    if (!(hasBounds || !fitsToBounds(gravity)) || !(content.size.width > 0) || !(content.size.height > 0)) {
        return layout;
    }
    const bool scalesToTargetResolution = content.vectorGlyph != nullptr;
    if (!scalesToTargetResolution) {
        scale = content.scale;
        layout.contentsScaleFactor_ = scale;
        bounds = sizeRoundToScale(size, scale);
    }
    layout.contentsTransform_ = contentsTransformForUpOrientation(
        content,
        gravity,
        {0, 0, bounds.width, bounds.height},
        source->size(),
        scale,
        scalesToTargetResolution,
        layout.renderSize_
    );
    layout.renderSize_ = {std::abs(layout.renderSize_.width), std::abs(layout.renderSize_.height)};
    if (fitsToBounds(gravity) && !(layout.renderSize_.width != 0 && layout.renderSize_.height != 0)) {
        return layout;
    }
    std::shared_ptr<const ipr::ImageSource> contents = source->source();
    if (content.vectorGlyph) {
        constexpr double sizeTolerance = std::numeric_limits<float>::epsilon();
        if (std::abs(layout.renderSize_.width - content.size.width) < sizeTolerance &&
            std::abs(layout.renderSize_.height - content.size.height) < sizeTolerance &&
            scale == content.scale) {
            contents = content.vectorGlyph->contentRendition();
        } else {
            // -[CUINamedVectorGlyph _rasterizeImageUsingScaleFactor:forTargetSize:...] sizes the bitmap as
            // the target size times the scale, rounded up.
            const auto width = static_cast<size_t>(std::ceil(layout.renderSize_.width * scale - 1e-6));
            const auto height = static_cast<size_t>(std::ceil(layout.renderSize_.height * scale - 1e-6));
            contents = content.vectorGlyph->renditionWithPixelSize(width, height);
        }
    }
    if (!contents) {
        return layout;
    }
    layout.contents_ = std::make_shared<ipr::ImageContent>(std::move(contents));
    layout.contents_->setScale(scale);
    return layout;
}

const std::shared_ptr<ipr::ImageContent> &ImageContentLayout::contents() const {
    return contents_;
}

bool ImageContentLayout::hasContents() const {
    return contents_ != nullptr;
}

const ipr::AffineTransform &ImageContentLayout::contentsTransform() const {
    return contentsTransform_;
}

double ImageContentLayout::contentsScaleFactor() const {
    return contentsScaleFactor_;
}

ipr::Size ImageContentLayout::renderSize() const {
    return renderSize_;
}
} // namespace uiui::detail
