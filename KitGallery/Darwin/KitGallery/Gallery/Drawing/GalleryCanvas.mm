//
//  Created by ktiays on 2026/11/10.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#import <TargetConditionals.h>
#if TARGET_OS_IOS
#import <UIKit/UIKit.h>
typedef UIColor PlatformColor;
typedef UIBezierPath PlatformPath;
#else
#import <AppKit/AppKit.h>
typedef NSColor PlatformColor;
typedef NSBezierPath PlatformPath;
#endif
#include "KitGallery/Darwin/KitGallery/Gallery/Drawing/GalleryCanvas.h"
#include "Scene/ImageContent.h"
#include <vector>

// The Core Graphics canvas: a top-down bitmap context with the platform's color and path classes,
// as the tab bar scene drew its contents before the canvas was shared with the browser build.
namespace {
class BitmapSource : public ipr::ImageSource {
    public:
    explicit BitmapSource(CGImageRef image) : image_(CGImageRetain(image)) {}

    ~BitmapSource() override {
        CGImageRelease(image_);
    }

    ipr::Size pixelSize() const override {
        return {double(CGImageGetWidth(image_)), double(CGImageGetHeight(image_))};
    }

    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override {
        pixels.assign(width * height * 4, 0);
        auto colorSpace = CGColorSpaceCreateDeviceRGB();
        auto context = CGBitmapContextCreate(
            pixels.data(),
            width,
            height,
            8,
            width * 4,
            colorSpace,
            kCGBitmapByteOrder32Little | static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedFirst)
        );
        CGColorSpaceRelease(colorSpace);
        if (!context) {
            return false;
        }
        CGContextDrawImage(context, CGRectMake(0, 0, contentSize.width, contentSize.height), image_);
        CGContextRelease(context);
        return true;
    }

    private:
    CGImageRef image_;
};

CGRect rect(ipr::Rect value) {
    return CGRectMake(value.origin.x, value.origin.y, value.size.width, value.size.height);
}

class CoreGraphicsCanvas final : public GalleryCanvas {
    public:
    explicit CoreGraphicsCanvas(CGContextRef context) : context_(context) {}

    void fillRect(ipr::Rect value, GalleryColor color) override {
        [[PlatformColor colorWithRed:color.red green:color.green blue:color.blue alpha:color.alpha] setFill];
        [[PlatformPath bezierPathWithRect:rect(value)] fill];
    }

    void fillEllipse(ipr::Rect value, GalleryColor color) override {
        [[PlatformColor colorWithRed:color.red green:color.green blue:color.blue alpha:color.alpha] setFill];
        [[PlatformPath bezierPathWithOvalInRect:rect(value)] fill];
    }

    // Draws the image into the top-down context at `frame`, in points.
    void drawImage(const std::shared_ptr<const uiui::Image> &image, ipr::Rect value) override {
        const CGRect frame = rect(value);
        std::vector<uint8_t> pixels;
        const auto size = image->pixelSize();
        if (!image->source()->rasterize(size.width, size.height, size, pixels)) {
            return;
        }
        auto space = CGColorSpaceCreateDeviceRGB();
        auto bitmap = CGBitmapContextCreate(
            pixels.data(),
            size.width,
            size.height,
            8,
            size.width * 4,
            space,
            kCGBitmapByteOrder32Little | static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedFirst)
        );
        CGColorSpaceRelease(space);
        if (!bitmap) {
            return;
        }
        auto bitmapImage = CGBitmapContextCreateImage(bitmap);
        CGContextSaveGState(context_);
        CGContextTranslateCTM(context_, 0, CGRectGetMaxY(frame) + CGRectGetMinY(frame));
        CGContextScaleCTM(context_, 1, -1);
        CGContextDrawImage(context_, frame, bitmapImage);
        CGContextRestoreGState(context_);
        CGImageRelease(bitmapImage);
        CGContextRelease(bitmap);
    }

    private:
    CGContextRef context_;
};
} // namespace

std::shared_ptr<ipr::ImageContent>
makeGalleryImageContent(ipr::Size size, const std::function<void(GalleryCanvas &)> &draw) {
    const double scale = 3;
    auto colorSpace = CGColorSpaceCreateDeviceRGB();
    auto context = CGBitmapContextCreate(
        nullptr,
        size.width * scale,
        size.height * scale,
        8,
        0,
        colorSpace,
        kCGBitmapByteOrder32Little | static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedFirst)
    );
    CGColorSpaceRelease(colorSpace);
    CGContextTranslateCTM(context, 0, size.height * scale);
    CGContextScaleCTM(context, scale, -scale);
    CoreGraphicsCanvas canvas(context);
#if TARGET_OS_IOS
    UIGraphicsPushContext(context);
    draw(canvas);
    UIGraphicsPopContext();
#else
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:context flipped:YES];
    draw(canvas);
    [NSGraphicsContext restoreGraphicsState];
#endif
    auto image = CGBitmapContextCreateImage(context);
    auto result = std::make_shared<ipr::ImageContent>(std::make_shared<BitmapSource>(image));
    result->setScale(scale);
    CGImageRelease(image);
    CGContextRelease(context);
    return result;
}
