//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#import <QuartzCore/CAMetalLayer.h>
#include <functional>
#include <memory>

namespace uiui::detail {
// All methods run on the main thread. Only acquisition executes on the private queue.
class DrawableProvider : public std::enable_shared_from_this<DrawableProvider> {
    public:
    DrawableProvider();

    // Acquires on the private queue and invokes `ready` on the main thread once the drawable is
    // held. Ignored while a request is pending or a drawable is held.
    void request(std::function<id<CAMetalDrawable>()> acquire, std::function<void()> ready);

    id<CAMetalDrawable> take();

    bool isPending() const;

    bool holdsDrawable() const;

    // Drops a held drawable and discards the result of a pending request when it arrives.
    void cancel();

    private:
    dispatch_queue_t queue_;
    id<CAMetalDrawable> drawable_;
    bool pending_ = false;
    uint64_t generation_ = 0;
};
} // namespace uiui::detail
