//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Platform/Apple/Presentation/LayerOutput.h"
#include "Metal/FrozenInput.h"
#include "Metal/RenderContext.h"
#include "Metal/RenderOutput.h"
#import <QuartzCore/CAMetalLayer.h>
#import <TargetConditionals.h>
#import <os/log.h>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <mutex>

namespace uiui::detail {
// UIUI_RENDER_THREAD=1 renders on an IPR render thread, when every registered factory accepts
// frozen input; the choice is fixed for the host's lifetime.
inline bool usesRenderThread() {
    if (!getenv("UIUI_RENDER_THREAD")) {
        return false;
    }
    if (!ipr::metal::registeredFactoriesAcceptFrozenInput()) {
        os_log_error(
            OS_LOG_DEFAULT,
            "UiUi: UIUI_RENDER_THREAD ignored: a registered factory does not accept frozen input"
        );
        return false;
    }
    return true;
}

// The output an IPR render thread draws into (`UIUI_RENDER_THREAD=1`). `render` and
// `schedulePresentation` run on the render thread and never wait for a drawable: without one of
// the frame's size, `render` draws nothing and asks for one, which a private queue acquires. Every
// request that completes wakes the render thread, which asks again while it still owes a frame: a
// drawable that was discarded, of another size or not given (then after a refresh) never leaves it
// waiting. Each presented frame asks for the next drawable, so a
// host that goes idle calls `releaseHeldDrawable`. The layer's drawable size is set on the main
// thread.
// `discard` and `presentedFrames` may be called from any thread.
class RenderThreadLayerOutput final : public ipr::metal::RenderOutput {
    public:
    RenderThreadLayerOutput(CAMetalLayer *layer, std::shared_ptr<FrameStatistics> statistics)
        : state_(std::make_shared<State>()), statistics_(std::move(statistics)) {
        state_->layer = layer;
        dispatch_queue_attr_t attributes =
            dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INTERACTIVE, 0);
        state_->queue = dispatch_queue_create("me.ktiays.UiUi.render-thread-drawable", attributes);
    }

    // Wakes the render thread when a drawable arrives; set before the first frame.
    void setWaker(std::function<void()> waker) {
        std::lock_guard lock(state_->mutex);
        state_->waker = std::move(waker);
    }

    // Records each presented frame with the commit version `drawnCommitVersion` returns on the
    // render thread; set before the first commit.
    void
    setPresentationLog(std::shared_ptr<PresentationLog> log, std::function<uint64_t()> drawnCommitVersion) {
        presentationLog_ = std::move(log);
        drawnCommitVersion_ = std::move(drawnCommitVersion);
    }

    void
    render(ipr::metal::RenderContext &context, const std::function<void(id<MTLTexture>)> &draw) override {
        const size_t width = static_cast<size_t>(context.drawablePixelSize.width);
        const size_t height = static_cast<size_t>(context.drawablePixelSize.height);
        id<CAMetalDrawable> drawable;
        {
            std::lock_guard lock(state_->mutex);
            drawable = state_->drawable;
            state_->drawable = nil;
            currentGeneration_ = state_->generation;
        }
        if (drawable && drawable.texture.width == width && drawable.texture.height == height) {
            current_ = drawable;
            draw(drawable.texture);
            // A frame that was not committed never scheduled presentation: the drawable returns to
            // the layer's pool here instead of being shown.
            current_ = nil;
            return;
        }
        request(width, height);
    }

    void
    schedulePresentation(ipr::metal::RenderContext &context, id<MTLCommandBuffer> commandBuffer) override {
        id<CAMetalDrawable> drawable = current_;
        current_ = nil;
        if (!drawable) {
            return;
        }
        {
            std::lock_guard lock(state_->mutex);
            if (state_->generation != currentGeneration_) {
                // Discarded while this frame was encoded (the view was hidden): it is not shown.
                return;
            }
        }
#if !TARGET_OS_SIMULATOR
        if (statistics_) {
            std::weak_ptr<FrameStatistics> weak = statistics_;
            [drawable addPresentedHandler:^(id<MTLDrawable> presented) {
              const double time = presented.presentedTime;
              dispatch_async(dispatch_get_main_queue(), ^{
                if (const auto statistics = weak.lock()) {
                    statistics->recordPresentation(time > 0 ? time : CACurrentMediaTime());
                }
              });
            }];
        }
#endif
        uint64_t submission = 0;
        if (presentationLog_) {
            submission = presentationLog_->reserveSubmission();
            PresentationLog::submitCommit(
                presentationLog_, drawnCommitVersion_(), submission, CACurrentMediaTime()
            );
            PresentationLog::gpu(submission, commandBuffer);
            PresentationLog::surface(submission, drawable.texture.iosurface);
#if !TARGET_OS_SIMULATOR
            [drawable addPresentedHandler:^(id<MTLDrawable> presented) {
              PresentationLog::present(submission, presented.presentedTime);
            }];
#endif
        }
#if TARGET_OS_SIMULATOR
        // The simulator's Metal has no `presentDrawable:afterMinimumDuration:`.
        [commandBuffer presentDrawable:drawable];
#else
        const double minimumDuration = minimumPresentationDuration_.load(std::memory_order_relaxed);
        if (minimumDuration > 0) {
            if (presentationLog_) {
                PresentationLog::pacing(submission, minimumDuration);
            }
            [commandBuffer presentDrawable:drawable afterMinimumDuration:minimumDuration];
        } else {
            [commandBuffer presentDrawable:drawable];
        }
#endif
        ++presentedFrames_;
        // The next frame finds its drawable held instead of waiting a round trip.
        request(drawable.texture.width, drawable.texture.height);
    }

    // Drops a held drawable and the result of a pending request, and keeps a frame being encoded
    // from being shown, for example when the view is hidden. The render thread draws again when it
    // resumes.
    void discard() {
        std::lock_guard lock(state_->mutex);
        state_->drawable = nil;
        ++state_->generation;
    }

    // Presents with `presentDrawable:afterMinimumDuration:` for `seconds` when positive, with
    // `presentDrawable:` otherwise (`usesMinimumPresentationDuration`); any thread.
    void setMinimumPresentationDuration(double seconds) {
        minimumPresentationDuration_.store(seconds, std::memory_order_relaxed);
    }

    // Returns a held drawable to the layer's pool when the host goes idle. A pending request still
    // completes: the render thread may be waiting for it to draw the last commit.
    void releaseHeldDrawable() {
        std::lock_guard lock(state_->mutex);
        state_->drawable = nil;
    }

    size_t presentedFrames() const {
        return presentedFrames_.load();
    }

    private:
    struct State {
        std::mutex mutex;
        __weak CAMetalLayer *layer;
        dispatch_queue_t queue;
        std::function<void()> waker;
        id<CAMetalDrawable> drawable;
        bool pending = false;
        uint64_t generation = 0;
        // The drawable size last set on the layer, in pixels.
        size_t layerWidth = 0;
        size_t layerHeight = 0;
    };

    // Acquires a drawable of this size. The size is set on the main thread first when it changed,
    // and `nextDrawable`, which can wait for the layer's pool, runs on the private queue.
    void request(size_t width, size_t height) {
        bool resize = false;
        uint64_t generation = 0;
        {
            std::lock_guard lock(state_->mutex);
            if (state_->pending || width == 0 || height == 0) {
                return;
            }
            state_->pending = true;
            generation = state_->generation;
            resize = state_->layerWidth != width || state_->layerHeight != height;
        }
        std::shared_ptr<State> state = state_;
        dispatch_block_t acquire = ^{
          CAMetalLayer *layer = state->layer;
          if (!layer) {
              std::lock_guard lock(state->mutex);
              state->pending = false;
              return;
          }
          id<CAMetalDrawable> drawable = [layer nextDrawable];
          std::function<void()> waker;
          {
              std::lock_guard lock(state->mutex);
              state->pending = false;
              // A drawable of another size or of a discarded generation is dropped; the render
              // thread is woken either way and asks again for the frame it still owes.
              if (drawable && state->generation == generation && drawable.texture.width == width &&
                  drawable.texture.height == height) {
                  state->drawable = drawable;
              }
              waker = state->waker;
          }
          if (!waker) {
              return;
          }
          if (!drawable) {
              // The layer had none to give (nextDrawable timed out or failed): try again after a
              // refresh rather than at once.
              dispatch_after(
                  dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 60),
                  dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0),
                  ^{
                    waker();
                  }
              );
              return;
          }
          waker();
        };
        if (!resize) {
            dispatch_async(state->queue, acquire);
            return;
        }
        dispatch_async(dispatch_get_main_queue(), ^{
          CAMetalLayer *layer = state->layer;
          if (layer) {
              const CGSize size = CGSizeMake(width, height);
              if (!CGSizeEqualToSize(layer.drawableSize, size)) {
                  layer.drawableSize = size;
              }
              std::lock_guard lock(state->mutex);
              state->layerWidth = width;
              state->layerHeight = height;
          }
          dispatch_async(state->queue, acquire);
        });
    }

    std::shared_ptr<State> state_;
    std::shared_ptr<FrameStatistics> statistics_;
    std::shared_ptr<PresentationLog> presentationLog_;
    std::atomic<double> minimumPresentationDuration_{0};
    std::function<uint64_t()> drawnCommitVersion_;
    // The drawable of the frame being encoded and the generation it was taken in, render thread
    // only.
    id<CAMetalDrawable> current_;
    uint64_t currentGeneration_ = 0;
    std::atomic<size_t> presentedFrames_{0};
};
} // namespace uiui::detail
