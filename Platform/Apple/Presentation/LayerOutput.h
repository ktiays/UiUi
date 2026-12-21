//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Platform/Apple/Presentation/DrawableProvider.h"
#include "Platform/Apple/Presentation/PresentationLog.h"
#include "Metal/RenderContext.h"
#include "Metal/RenderOutput.h"
#include "Rendering/FrameMetrics.h"
#include "UiUi/Views/View/LayoutStatistics.h"
#import <Foundation/Foundation.h>
#import <TargetConditionals.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <mach/mach.h>
#include <mutex>
#include <sys/resource.h>
#include <cstdio>
#include <vector>

namespace uiui::detail {
/// GPU and encode times of the frames that completed on the GPU, recorded from the renderer's
/// frame metrics on the thread that renders and summarized by the per-second line on the main
/// thread. Frames that were skipped or not submitted are not recorded.
class CompletedFrameSamples {
    public:
    struct Summary {
        double gpuP50 = 0;
        double gpuP90 = 0;
        double gpuMax = 0;
        double encodeP50 = 0;
        double encodeP90 = 0;
        /// Render, blit and compute encoders per completed frame.
        double encoders = 0;
        /// Layers the renderer analyzed per completed frame.
        double sceneNodes = 0;
        uint64_t frames = 0;
    };

    void record(const ipr::FrameMetrics &metrics) {
        if (!metrics.completed) {
            return;
        }
        std::lock_guard lock(mutex_);
        if (metrics.gpuTimeAvailable) {
            gpuMS_.push_back(metrics.gpuMS);
        }
        encodeMS_.push_back(metrics.encodeMS);
        encoders_ += metrics.renderEncoders + metrics.blitEncoders + metrics.computeEncoders;
        sceneNodes_ += metrics.analyzedLayers;
        ++frames_;
    }

    /// The frames recorded since the previous call, which starts the next period.
    Summary take() {
        std::vector<double> gpu;
        std::vector<double> encode;
        uint64_t encoders = 0;
        uint64_t sceneNodes = 0;
        uint64_t frames = 0;
        {
            std::lock_guard lock(mutex_);
            gpu.swap(gpuMS_);
            encode.swap(encodeMS_);
            std::swap(encoders, encoders_);
            std::swap(sceneNodes, sceneNodes_);
            std::swap(frames, frames_);
        }
        Summary summary;
        summary.gpuP50 = percentile(gpu, 0.5);
        summary.gpuP90 = percentile(gpu, 0.9);
        summary.gpuMax = gpu.empty() ? 0 : *std::max_element(gpu.begin(), gpu.end());
        summary.encodeP50 = percentile(encode, 0.5);
        summary.encodeP90 = percentile(encode, 0.9);
        summary.encoders = frames ? double(encoders) / double(frames) : 0;
        summary.sceneNodes = frames ? double(sceneNodes) / double(frames) : 0;
        summary.frames = frames;
        return summary;
    }

    private:
    /// Nearest-rank percentile over `values`.
    static double percentile(std::vector<double> &values, double fraction) {
        if (values.empty()) {
            return 0;
        }
        std::sort(values.begin(), values.end());
        const double rank = std::ceil(fraction * double(values.size())) - 1;
        const size_t index = size_t(std::clamp(rank, 0.0, double(values.size() - 1)));
        return values[index];
    }

    std::mutex mutex_;
    std::vector<double> gpuMS_;
    std::vector<double> encodeMS_;
    uint64_t encoders_ = 0;
    uint64_t sceneNodes_ = 0;
    uint64_t frames_ = 0;
};

/// Per-second host counters, printed to stderr when `UIUI_FRAME_STATS` is set. Main thread only.
struct FrameStatistics {
    double periodStart = 0;
    uint64_t ticks = 0;
    uint64_t presented = 0;
    uint64_t deferredNoDrawable = 0;
    uint64_t deferredInFlight = 0;
    uint64_t skippedNoRedraw = 0;
    uint64_t ticksOver33 = 0;
    double updateSeconds = 0;
    double renderSeconds = 0;
    double maxTickSeconds = 0;
    double maxGapSeconds = 0;
    double lastTickEnd = 0;
    double lastPresentation = 0;
    double presentationIntervalSum = 0;
    double presentationIntervalMax = 0;
    uint64_t presentationIntervals = 0;
    double requestToReadySum = 0;
    double requestToReadyMax = 0;
    uint64_t requestToReadyCount = 0;
    double readyToSubmitSum = 0;
    double readyToSubmitMax = 0;
    uint64_t readyToSubmitCount = 0;
    /// Process CPU time (user + system, every thread) at the start of the period, so the line
    /// reports the whole process as a percentage of one core, not just the render callback.
    double cpuSecondsAtPeriodStart = -1;
    uint64_t pausedTicks = 0;
    /// The owning thread's layout counters at the start of the period; the line reports the
    /// difference.
    LayoutStatistics layoutAtPeriodStart = layoutStatistics();
    /// The device the host renders with; the line reports its total allocation, as `IPR_FRAME`
    /// lines do, so a timing run records memory without frame metrics.
    id<MTLDevice> device = nil;
    /// Completed frames of the period, recorded by the frame metrics handler the host installs;
    /// the line reports their GPU and encode percentiles.
    std::shared_ptr<CompletedFrameSamples> completedFrames = std::make_shared<CompletedFrameSamples>();

    static double processCPUSeconds() {
        rusage usage{};
        if (getrusage(RUSAGE_SELF, &usage) != 0) {
            return 0;
        }
        return usage.ru_utime.tv_sec + usage.ru_utime.tv_usec / 1e6 + usage.ru_stime.tv_sec +
               usage.ru_stime.tv_usec / 1e6;
    }

    /// The process's physical footprint in bytes (TASK_VM_INFO), the figure the system limits an
    /// app by.
    static uint64_t physicalFootprint() {
        task_vm_info_data_t info;
        mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
        if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) !=
            KERN_SUCCESS) {
            return 0;
        }
        return info.phys_footprint;
    }

    void recordPresentation(double time) {
        if (lastPresentation > 0) {
            const double interval = time - lastPresentation;
            presentationIntervalSum += interval;
            presentationIntervalMax = std::max(presentationIntervalMax, interval);
            ++presentationIntervals;
        }
        lastPresentation = time;
        ++presented;
    }

    void flushIfDue(double now) {
        if (periodStart == 0) {
            periodStart = now;
            cpuSecondsAtPeriodStart = processCPUSeconds();
            return;
        }
        if (now - periodStart < 1) {
            return;
        }
        const double ms = 1000;
        const double period = now - periodStart;
        const double cpuNow = processCPUSeconds();
        const double cpuPercent = cpuSecondsAtPeriodStart >= 0 && period > 0
                                      ? (cpuNow - cpuSecondsAtPeriodStart) / period * 100
                                      : 0;
        const LayoutStatistics layout = layoutStatistics();
        const CompletedFrameSamples::Summary gpu = completedFrames->take();
        fprintf(
            stderr,
            "UIUI_STATS ticks=%llu presented=%llu deferredNoDrawable=%llu deferredInFlight=%llu "
            "skippedNoRedraw=%llu updateMs=%.2f renderMs=%.2f maxTickMs=%.2f maxGapMs=%.2f ticksOver33=%llu "
            "presentIntervalMeanMs=%.2f presentIntervalMaxMs=%.2f requestToReadyMeanMs=%.2f "
            "requestToReadyMaxMs=%.2f readyToSubmitMeanMs=%.2f readyToSubmitMaxMs=%.2f "
            "processCpuPercent=%.1f periodS=%.2f pausedTicks=%llu layoutEntries=%llu layoutVisits=%llu "
            "layoutSubviewsCalls=%llu safeAreaComputations=%llu layoutSkipped=%llu layoutVerifyFailures=%llu "
            "sceneNodes=%.1f gpuMsP50=%.3f gpuMsP90=%.3f gpuMsMax=%.3f encodeMsP50=%.3f "
            "encodeMsP90=%.3f encoders=%.1f frames=%llu deviceAllocated=%llu footprint=%llu thermalState=%ld "
            "lowPower=%d time=%.6f\n",
            (unsigned long long)ticks,
            (unsigned long long)presented,
            (unsigned long long)deferredNoDrawable,
            (unsigned long long)deferredInFlight,
            (unsigned long long)skippedNoRedraw,
            updateSeconds * ms,
            renderSeconds * ms,
            maxTickSeconds * ms,
            maxGapSeconds * ms,
            (unsigned long long)ticksOver33,
            presentationIntervals ? presentationIntervalSum / presentationIntervals * ms : 0.0,
            presentationIntervalMax * ms,
            requestToReadyCount ? requestToReadySum / requestToReadyCount * ms : 0.0,
            requestToReadyMax * ms,
            readyToSubmitCount ? readyToSubmitSum / readyToSubmitCount * ms : 0.0,
            readyToSubmitMax * ms,
            cpuPercent,
            period,
            (unsigned long long)pausedTicks,
            (unsigned long long)(layout.entries - layoutAtPeriodStart.entries),
            (unsigned long long)(layout.visits - layoutAtPeriodStart.visits),
            (unsigned long long)(layout.layoutSubviewsCalls - layoutAtPeriodStart.layoutSubviewsCalls),
            (unsigned long long)(layout.safeAreaComputations - layoutAtPeriodStart.safeAreaComputations),
            (unsigned long long)(layout.skippedSubviews - layoutAtPeriodStart.skippedSubviews),
            (unsigned long long)(layout.verificationFailures - layoutAtPeriodStart.verificationFailures),
            gpu.sceneNodes,
            gpu.gpuP50,
            gpu.gpuP90,
            gpu.gpuMax,
            gpu.encodeP50,
            gpu.encodeP90,
            gpu.encoders,
            (unsigned long long)gpu.frames,
            (unsigned long long)(device ? device.currentAllocatedSize : 0),
            (unsigned long long)physicalFootprint(),
            // NSProcessInfoThermalState: 0 nominal, 1 fair, 2 serious, 3 critical. A device can
            // heat up during a scene, so the state is sampled every period, not only at its start.
            (long)NSProcessInfo.processInfo.thermalState,
            NSProcessInfo.processInfo.lowPowerModeEnabled ? 1 : 0,
            // The period's end in CACurrentMediaTime seconds, the clock of the scene and
            // presentation records, so a log without presentation records still places the line.
            now
        );
        const double lastTick = lastTickEnd;
        const double lastPresented = lastPresentation;
        id<MTLDevice> statisticsDevice = device;
        std::shared_ptr<CompletedFrameSamples> samples = std::move(completedFrames);
        *this = FrameStatistics{};
        device = statisticsDevice;
        completedFrames = std::move(samples);
        layoutAtPeriodStart = layout;
        periodStart = now;
        cpuSecondsAtPeriodStart = cpuNow;
        lastTickEnd = lastTick;
        lastPresentation = lastPresented;
    }
};

// UIUI_PRESENT_MIN_DURATION=1 presents every `CAMetalLayer` drawable with
// `presentDrawable:afterMinimumDuration:` for one refresh of the host's preferred rate instead of
// `presentDrawable:`: a measurement switch for ProMotion pacing (Apple's suggestion for a 12.5 and
// 20.8 ms cadence), off by default. The choice is fixed for the host's lifetime.
inline bool usesMinimumPresentationDuration() {
    return getenv("UIUI_PRESENT_MIN_DURATION") != nullptr;
}

class LayerOutput final : public ipr::metal::RenderOutput {
    public:
    explicit LayerOutput(CAMetalLayer *layer) : layer_(layer) {}

    void setStatistics(std::shared_ptr<FrameStatistics> statistics) {
        statistics_ = std::move(statistics);
    }

    void setPresentationLog(std::shared_ptr<PresentationLog> log) {
        presentationLog_ = std::move(log);
    }

    bool prepare(CGSize size, std::function<void()> ready) {
        if (drawable_ && drawable_.texture.width == size.width && drawable_.texture.height == size.height) {
            return true;
        }
        drawable_ = provider_->take();
        if (drawable_ && drawable_.texture.width == size.width && drawable_.texture.height == size.height) {
            return true;
        }
        drawable_ = nil;
        CAMetalLayer *layer = layer_;
        if (!layer || provider_->isPending()) {
            return false;
        }
        if (!CGSizeEqualToSize(layer.drawableSize, size)) {
            layer.drawableSize = size;
        }
        requestedAt_ = CACurrentMediaTime();
        // The provider only invokes `ready` while it is alive, and it is owned by this output.
        provider_->request(
            [layer] { return [layer nextDrawable]; },
            [this, ready = std::move(ready)] {
                readyAt_ = CACurrentMediaTime();
                if (presentationLog_ && requestedAt_ > 0) {
                    presentationLog_->drawableReady(requestedAt_, readyAt_);
                }
                if (statistics_ && requestedAt_ > 0) {
                    const double latency = readyAt_ - requestedAt_;
                    statistics_->requestToReadySum += latency;
                    statistics_->requestToReadyMax = std::max(statistics_->requestToReadyMax, latency);
                    ++statistics_->requestToReadyCount;
                }
                ready();
            }
        );
        return false;
    }

    void
    render(ipr::metal::RenderContext &context, const std::function<void(id<MTLTexture>)> &draw) override {
        CAMetalLayer *layer = layer_;
        if (!layer) {
            return;
        }
        current_ = drawable_;
        drawable_ = nil;
        if (!current_) {
            return;
        }
        if (statistics_ && readyAt_ > 0) {
            const double latency = CACurrentMediaTime() - readyAt_;
            statistics_->readyToSubmitSum += latency;
            statistics_->readyToSubmitMax = std::max(statistics_->readyToSubmitMax, latency);
            ++statistics_->readyToSubmitCount;
        }
        readyAt_ = 0;
        draw(current_.texture);
        // A frame that was not committed never scheduled presentation: the drawable returns to
        // the layer's pool here instead of being shown.
        current_ = nil;
    }

    void
    schedulePresentation(ipr::metal::RenderContext &context, id<MTLCommandBuffer> commandBuffer) override {
        id<CAMetalDrawable> drawable = current_;
        current_ = nil;
        if (!drawable) {
            return;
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
            submission = presentationLog_->submit();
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
        // The command buffer keeps the drawable alive until it is presented.
        ++presentedFrames_;
    }

    bool holdsDrawable() const {
        return drawable_ != nil || provider_->holdsDrawable();
    }

    // Presents with `presentDrawable:afterMinimumDuration:` for `seconds` when positive, with
    // `presentDrawable:` otherwise (`UIUI_PRESENT_MIN_DURATION=1`, a measurement switch).
    void setMinimumPresentationDuration(double seconds) {
        minimumPresentationDuration_.store(seconds, std::memory_order_relaxed);
    }

    // Drops a held drawable and any pending request, for example when the view is hidden.
    void discard() {
        drawable_ = nil;
        provider_->cancel();
        readyAt_ = 0;
    }

    size_t presentedFrames_ = 0;

    private:
    __weak CAMetalLayer *layer_;
    id<CAMetalDrawable> drawable_;
    id<CAMetalDrawable> current_;
    std::shared_ptr<uiui::detail::DrawableProvider> provider_ =
        std::make_shared<uiui::detail::DrawableProvider>();
    std::shared_ptr<FrameStatistics> statistics_;
    std::shared_ptr<PresentationLog> presentationLog_;
    std::atomic<double> minimumPresentationDuration_{0};
    double requestedAt_ = 0;
    double readyAt_ = 0;
};

} // namespace uiui::detail
