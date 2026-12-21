//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#import <IOSurface/IOSurfaceRef.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <dispatch/dispatch.h>
#include <memory>

namespace uiui::detail {
/// Correlated update, submission, and presentation records printed to stderr when
/// `UIUI_PRESENT_LOG` is set.
///
/// - `UIUI_INTERVAL phase=open|close time=<s>`: the host's display link resumed or paused, so the
///   interval between an open and its close is the time in which a frame could be due.
/// - `UIUI_UPDATE update=<id> kind=tick|input time=<s> timestamp=<s> target=<s> refresh=<s>
///   required=<0|1> input=<s|-> preference=spring60|maximum|pointer rate=<Hz>`: one display-link
///   tick or one input event handled outside a tick. `required` is whether a redraw or an update
///   was pending before it ran; `input` is the earliest event time consumed by this update.
/// - `UIUI_SUBMIT update=<id> submission=<id> time=<s>`: a frame scheduled for presentation after
///   the given update. Submission identifiers are the host's own and increase monotonically.
/// - `UIUI_SKIP update=<id> reason=noRedraw|inFlight|noDrawable`: the host rendered nothing after
///   the given update. `noRedraw` means the update left nothing to draw, so its refresh needs no
///   new frame; the other reasons are frames that were due and could not be submitted.
/// - `UIUI_PRESENT submission=<id> presented=<s>|invalid`: the drawable's raw `presentedTime`; zero
///   means the drawable was never shown and is reported as invalid, never replaced by another clock.
/// - `UIUI_SURFACE submission=<id> surface=<IOSurface ID>`: the IOSurface ID of the `CAMetalLayer`
///   drawable that the submission draws into.
/// - `UIUI_PACING submission=<id> minimumDuration=<s>`: the submission's drawable was presented
///   with `presentDrawable:afterMinimumDuration:`, a measurement switch (`UIUI_PRESENT_MIN_DURATION=1`,
///   one refresh of the preferred rate); absent when it was presented with `presentDrawable:`.
/// - `UIUI_GPU submission=<id> start=<s> end=<s>`: the command buffer's GPU start and end times of
///   the submission (host time, the clock of every other record); omitted when the GPU reported
///   none or the buffer failed.
/// - `UIUI_DRAWABLE requested=<s> ready=<s>`: a drawable requested ahead of a frame and the time it
///   arrived on the main thread (synchronous host only).
/// - `UIUI_TOUCH event=<s> delivered=<s>`: a touch's own timestamp and the time UIKit delivered it
///   to the host.
///
/// Under `UIUI_RENDER_THREAD=1` an update posts a commit (`noteCommit`) and the render thread
/// submits the frame that draws it (`submitCommit`), so a submission names the update of the
/// newest commit it drew and its line can follow later updates. The host records only `noRedraw`
/// skips there: a frame that was due and not produced has no submission.
///
/// All times are `CACurrentMediaTime` seconds. Main thread only, except `reserveSubmission`,
/// `submitCommit`, `present`, `surface` and `gpu`.
class PresentationLog final {
    public:
    enum class UpdateKind { tick, input };

    enum class RefreshPreference { spring60, maximum, pointer };

    static bool isEnabled() {
        return getenv("UIUI_PRESENT_LOG") != nullptr;
    }

    void noteInput(double eventTime) {
        if (pendingInput_ < 0 || eventTime < pendingInput_) {
            pendingInput_ = eventTime;
        }
    }

    void setRefreshPreference(RefreshPreference preference, double rate) {
        preference_ = preference;
        rate_ = rate;
    }

    void beginUpdate(UpdateKind kind, double timestamp, double targetTimestamp, bool required) {
        ++update_;
        char input[32] = "-";
        if (pendingInput_ >= 0) {
            snprintf(input, sizeof(input), "%.6f", pendingInput_);
        }
        fprintf(
            stderr,
            "UIUI_UPDATE update=%llu kind=%s time=%.6f timestamp=%.6f target=%.6f refresh=%.6f required=%d "
            "input=%s preference=%s rate=%.1f\n",
            (unsigned long long)update_,
            kind == UpdateKind::tick ? "tick" : "input",
            CACurrentMediaTime(),
            timestamp,
            targetTimestamp,
            targetTimestamp > timestamp ? targetTimestamp - timestamp : 0.0,
            required ? 1 : 0,
            input,
            description(preference_),
            rate_
        );
        pendingInput_ = -1;
    }

    void openInterval() {
        if (open_) {
            return;
        }
        open_ = true;
        fprintf(stderr, "UIUI_INTERVAL phase=open time=%.6f\n", CACurrentMediaTime());
    }

    void closeInterval() {
        if (!open_) {
            return;
        }
        open_ = false;
        fprintf(stderr, "UIUI_INTERVAL phase=close time=%.6f\n", CACurrentMediaTime());
    }

    uint64_t submit() {
        const uint64_t submission = reserveSubmission();
        fprintf(
            stderr,
            "UIUI_SUBMIT update=%llu submission=%llu time=%.6f\n",
            (unsigned long long)update_,
            (unsigned long long)submission,
            CACurrentMediaTime()
        );
        return submission;
    }

    /// Any thread.
    uint64_t reserveSubmission() {
        return ++submission_;
    }

    /// The current update posted the commit of `version`.
    void noteCommit(uint64_t version) {
        if (version != 0) {
            commits_.push_back({version, update_});
        }
    }

    /// Any thread. The frame of `submission`, scheduled at `time`, draws the commit of `version`;
    /// the line is printed on the main queue, before the frame's `present` line.
    static void
    submitCommit(std::weak_ptr<PresentationLog> weak, uint64_t version, uint64_t submission, double time) {
        dispatch_async(dispatch_get_main_queue(), ^{
          const auto log = weak.lock();
          if (!log) {
              return;
          }
          // Frames draw commits in version order, so earlier commits are no longer needed.
          uint64_t update = 0;
          while (!log->commits_.empty() && log->commits_.front().version <= version) {
              update = log->commits_.front().update;
              log->commits_.pop_front();
          }
          if (update == 0) {
              update = log->lastSubmittedUpdate_;
          }
          log->lastSubmittedUpdate_ = update;
          fprintf(
              stderr,
              "UIUI_SUBMIT update=%llu submission=%llu time=%.6f\n",
              (unsigned long long)update,
              (unsigned long long)submission,
              time
          );
        });
    }

    enum class SkipReason { noRedraw, inFlight, noDrawable };

    void skip(SkipReason reason) {
        const char *name = reason == SkipReason::noRedraw   ? "noRedraw"
                           : reason == SkipReason::inFlight ? "inFlight"
                                                            : "noDrawable";
        fprintf(stderr, "UIUI_SKIP update=%llu reason=%s\n", (unsigned long long)update_, name);
    }

    /// Any thread: the drawable of `submission` was presented with
    /// `presentDrawable:afterMinimumDuration:` (`UIUI_PRESENT_MIN_DURATION=1`).
    static void pacing(uint64_t submission, double minimumDuration) {
        dispatch_async(dispatch_get_main_queue(), ^{
          fprintf(
              stderr,
              "UIUI_PACING submission=%llu minimumDuration=%.6f\n",
              (unsigned long long)submission,
              minimumDuration
          );
        });
    }

    /// Any thread. The line is printed on the main queue so records never interleave; the recorded
    /// time is the raw presentation time, so the delay of printing does not affect it.
    static void present(uint64_t submission, double presentedTime) {
        dispatch_async(dispatch_get_main_queue(), ^{
          if (presentedTime > 0) {
              fprintf(
                  stderr,
                  "UIUI_PRESENT submission=%llu presented=%.6f\n",
                  (unsigned long long)submission,
                  presentedTime
              );
          } else {
              fprintf(
                  stderr, "UIUI_PRESENT submission=%llu presented=invalid\n", (unsigned long long)submission
              );
          }
        });
    }

    /// Any thread: the GPU interval of `submission`'s command buffer, printed on the main queue.
    // Main thread, after the contents were set at `set`.
    static void contents(uint64_t submission, double scheduled, double set) {
        fprintf(
            stderr,
            "UIUI_CONTENTS submission=%llu scheduled=%.6f set=%.6f\n",
            (unsigned long long)submission,
            scheduled,
            set
        );
    }

    static void surface(uint64_t submission, IOSurfaceRef surface) {
        if (!surface) {
            return;
        }
        const unsigned identifier = IOSurfaceGetID(surface);
        dispatch_async(dispatch_get_main_queue(), ^{
          fprintf(
              stderr, "UIUI_SURFACE submission=%llu surface=%u\n", (unsigned long long)submission, identifier
          );
        });
    }

    static void gpu(uint64_t submission, id<MTLCommandBuffer> commandBuffer) {
        [commandBuffer addCompletedHandler:^(id<MTLCommandBuffer> completed) {
          const double start = completed.GPUStartTime;
          const double end = completed.GPUEndTime;
          if (completed.status != MTLCommandBufferStatusCompleted || start <= 0 || end < start) {
              return;
          }
          dispatch_async(dispatch_get_main_queue(), ^{
            fprintf(
                stderr,
                "UIUI_GPU submission=%llu start=%.6f end=%.6f\n",
                (unsigned long long)submission,
                start,
                end
            );
          });
        }];
    }

    void touchDelivered(double eventTime) {
        fprintf(stderr, "UIUI_TOUCH event=%.6f delivered=%.6f\n", eventTime, CACurrentMediaTime());
    }

    void drawableReady(double requested, double ready) {
        fprintf(stderr, "UIUI_DRAWABLE requested=%.6f ready=%.6f\n", requested, ready);
    }

    private:
    static const char *description(RefreshPreference preference) {
        switch (preference) {
            case RefreshPreference::spring60:
                return "spring60";
            case RefreshPreference::maximum:
                return "maximum";
            case RefreshPreference::pointer:
                return "pointer";
        }
        return "spring60";
    }

    struct Commit {
        uint64_t version;
        uint64_t update;
    };

    uint64_t update_ = 0;
    std::atomic<uint64_t> submission_{0};
    std::deque<Commit> commits_;
    // A frame drawn again without a newer commit (a redraw request) keeps its update.
    uint64_t lastSubmittedUpdate_ = 0;
    double pendingInput_ = -1;
    RefreshPreference preference_ = RefreshPreference::spring60;
    double rate_ = 0;
    bool open_ = false;
};

} // namespace uiui::detail
