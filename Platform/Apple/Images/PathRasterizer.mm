//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/PathRasterizer.h"
#import <CoreGraphics/CoreGraphics.h>

namespace uiui::detail {
bool canRasterizeVectorGlyphs() {
    return true;
}

bool rasterizeVectorGlyph(
    const VectorGlyph &glyph,
    double originX,
    double originY,
    double scaleX,
    double scaleY,
    size_t width,
    size_t height,
    std::vector<uint8_t> &pixels
) {
    if (width == 0 || height == 0 || width > SIZE_MAX / 4 || height > SIZE_MAX / (width * 4)) {
        return false;
    }
    pixels.assign(width * height * 4, 0);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(
        pixels.data(),
        width,
        height,
        8,
        width * 4,
        space,
        kCGBitmapByteOrder32Little | static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedFirst)
    );
    CGColorSpaceRelease(space);
    if (!context) {
        return false;
    }
    // Bitmap contexts are y up with the first row of memory at the top, matching glyph units.
    CGContextTranslateCTM(context, originX, originY);
    CGContextScaleCTM(context, scaleX, scaleY);
    CGContextSetRGBFillColor(context, 0, 0, 0, 1);
    for (const auto &layer : glyph.layers) {
        const float *point = layer.points.data();
        for (const auto verb : layer.verbs) {
            switch (verb) {
                case VectorGlyph::Verb::Move:
                    CGContextMoveToPoint(context, point[0], point[1]);
                    point += 2;
                    break;
                case VectorGlyph::Verb::Line:
                    CGContextAddLineToPoint(context, point[0], point[1]);
                    point += 2;
                    break;
                case VectorGlyph::Verb::Quad:
                    CGContextAddQuadCurveToPoint(context, point[0], point[1], point[2], point[3]);
                    point += 4;
                    break;
                case VectorGlyph::Verb::Cubic:
                    CGContextAddCurveToPoint(
                        context, point[0], point[1], point[2], point[3], point[4], point[5]
                    );
                    point += 6;
                    break;
                case VectorGlyph::Verb::Close:
                    CGContextClosePath(context);
                    break;
            }
        }
        CGContextSetBlendMode(
            context, layer.operation == VectorGlyph::Operation::Clear ? kCGBlendModeClear : kCGBlendModeNormal
        );
        if (layer.fillRule == VectorGlyph::FillRule::EvenOdd) {
            CGContextEOFillPath(context);
        } else {
            CGContextFillPath(context);
        }
    }
    CGContextRelease(context);
    return true;
}
} // namespace uiui::detail
