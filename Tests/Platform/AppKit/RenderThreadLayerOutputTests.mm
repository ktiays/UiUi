//
//  Created by ktiays on 2026/9/28.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#include "Platform/Apple/Presentation/RenderThreadLayerOutput.h"
#include <atomic>
#include <functional>
#include <iostream>
#include <memory>

namespace {

int fail(const char *message) {
    std::cerr << message << "\n";
    return 1;
}

// Runs the main queue until `done` or the timeout; drawable size changes are applied there.
bool pumpUntil(const std::function<bool()> &done, double seconds) {
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while (!done() && deadline.timeIntervalSinceNow > 0) {
        [NSRunLoop.mainRunLoop runMode:NSDefaultRunLoopMode
                            beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.005]];
    }
    return done();
}

ipr::metal::RenderContext frameContext(double width, double height) {
    ipr::metal::RenderContext context;
    context.drawablePixelSize = {width, height};
    return context;
}

} // namespace

/// A render thread that asked for a drawable is woken whether or not one arrives, so a static page
/// whose last commit is consumed is drawn once a drawable can be had.
int main() {
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (!device) {
            std::cerr << "Metal device unavailable\n";
            return 2;
        }

        // A layer that has no drawable to give.
        {
            CAMetalLayer *layer = [CAMetalLayer layer];
            auto output = std::make_shared<uiui::detail::RenderThreadLayerOutput>(layer, nullptr);
            auto wakes = std::make_shared<std::atomic<int>>(0);
            output->setWaker([wakes] { ++*wakes; });
            auto context = frameContext(64, 64);
            bool drew = false;
            output->render(context, [&](id<MTLTexture>) { drew = true; });
            if (drew) {
                return fail("A layer without a device gave a drawable");
            }
            if (!pumpUntil([&] { return wakes->load() > 0; }, 2)) {
                return fail("A request that got no drawable never woke the render thread");
            }
        }

        // A request whose result is discarded (the view was hidden and shown again) while it is
        // pending: the render thread is woken, asks again and draws.
        {
            CAMetalLayer *layer = [CAMetalLayer layer];
            layer.device = device;
            layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
            auto output = std::make_shared<uiui::detail::RenderThreadLayerOutput>(layer, nullptr);
            auto wakes = std::make_shared<std::atomic<int>>(0);
            output->setWaker([wakes] { ++*wakes; });
            auto context = frameContext(64, 64);
            bool drew = false;
            const auto draw = [&](id<MTLTexture>) { drew = true; };
            output->render(context, draw);
            output->discard();
            // Asked again while the first request is pending: nothing new is requested.
            output->render(context, draw);
            if (!pumpUntil([&] { return wakes->load() > 0; }, 2)) {
                return fail("A discarded request never woke the render thread");
            }
            if (!pumpUntil(
                    [&] {
                        output->render(context, draw);
                        return drew;
                    },
                    2
                )) {
                return fail("The render thread never drew after the discarded request");
            }
        }
        std::cout << "Render thread drawable requests always wake the render thread\n";
    }
    return 0;
}
