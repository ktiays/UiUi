//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Platform/Apple/Presentation/DrawableProvider.h"

namespace uiui::detail {
DrawableProvider::DrawableProvider()
    : queue_(dispatch_queue_create("me.ktiays.UiUi.drawable", DISPATCH_QUEUE_SERIAL)) {}

void DrawableProvider::request(std::function<id<CAMetalDrawable>()> acquire, std::function<void()> ready) {
    if (pending_ || drawable_) {
        return;
    }
    pending_ = true;
    const auto weak = weak_from_this();
    const uint64_t generation = generation_;
    dispatch_async(queue_, ^{
      @autoreleasepool {
          id<CAMetalDrawable> drawable = acquire();
          dispatch_async(dispatch_get_main_queue(), ^{
            const auto provider = weak.lock();
            if (!provider || provider->generation_ != generation) {
                // Cancelled while acquiring: the drawable returns to the layer's pool.
                return;
            }
            provider->pending_ = false;
            provider->drawable_ = drawable;
            ready();
          });
      }
    });
}

id<CAMetalDrawable> DrawableProvider::take() {
    id<CAMetalDrawable> drawable = drawable_;
    drawable_ = nil;
    return drawable;
}

bool DrawableProvider::isPending() const {
    return pending_;
}

bool DrawableProvider::holdsDrawable() const {
    return drawable_ != nil;
}

void DrawableProvider::cancel() {
    ++generation_;
    pending_ = false;
    drawable_ = nil;
}
} // namespace uiui::detail
