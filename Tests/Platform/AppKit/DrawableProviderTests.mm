//
//  Created by ktiays on 2026/9/21.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Platform/Apple/Presentation/DrawableProvider.h"
#import <Foundation/Foundation.h>
#include <atomic>
#include <iostream>

int main() {
    @autoreleasepool {
        auto provider = std::make_shared<uiui::detail::DrawableProvider>();
        auto started = dispatch_semaphore_create(0);
        auto release = dispatch_semaphore_create(0);
        std::atomic<int> requests{0};
        std::atomic<bool> offMain{false};
        bool completed = false;
        bool onMain = false;
        provider->request(
            [&]() -> id<CAMetalDrawable> {
                ++requests;
                offMain = !NSThread.isMainThread;
                dispatch_semaphore_signal(started);
                dispatch_semaphore_wait(release, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC));
                return nil;
            },
            [&] {
                completed = true;
                onMain = NSThread.isMainThread;
            }
        );
        provider->request(
            [&]() -> id<CAMetalDrawable> {
                ++requests;
                return nil;
            },
            [] {}
        );
        const auto result = dispatch_semaphore_wait(started, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC));
        const bool responsive = result == 0 && provider->isPending() && !completed;
        dispatch_semaphore_signal(release);
        NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:2];
        while (!completed && deadline.timeIntervalSinceNow > 0) {
            [NSRunLoop.mainRunLoop runMode:NSDefaultRunLoopMode
                                beforeDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
        }
        if (!responsive || !completed || !onMain || !offMain || requests != 1 || provider->isPending() ||
            provider->take()) {
            std::cerr
                << "Drawable wait blocked the caller, queued duplicates, or completed on the wrong thread\n";
            return 1;
        }
        std::cout << "Drawable acquisition remains asynchronous and coalesced\n";

        // Cancellation drops the result of a request still in flight, and a later request is
        // served normally.
        auto cancelled = std::make_shared<uiui::detail::DrawableProvider>();
        auto gate = dispatch_semaphore_create(0);
        bool staleReady = false;
        bool freshReady = false;
        cancelled->request(
            [&]() -> id<CAMetalDrawable> {
                dispatch_semaphore_wait(gate, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC));
                return nil;
            },
            [&] { staleReady = true; }
        );
        cancelled->cancel();
        if (cancelled->isPending() || cancelled->holdsDrawable()) {
            std::cerr << "Cancellation left the provider pending\n";
            return 1;
        }
        cancelled->request([]() -> id<CAMetalDrawable> { return nil; }, [&] { freshReady = true; });
        dispatch_semaphore_signal(gate);
        deadline = [NSDate dateWithTimeIntervalSinceNow:2];
        while (!freshReady && deadline.timeIntervalSinceNow > 0) {
            [NSRunLoop.mainRunLoop runMode:NSDefaultRunLoopMode
                                beforeDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
        }
        [NSRunLoop.mainRunLoop runMode:NSDefaultRunLoopMode
                            beforeDate:[NSDate dateWithTimeIntervalSinceNow:.05]];
        if (staleReady || !freshReady || cancelled->isPending()) {
            std::cerr << "A cancelled request reported readiness, or the next request did not\n";
            return 1;
        }
        std::cout << "Cancelled acquisitions are discarded\n";
    }
}
