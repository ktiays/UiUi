//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/InputEvents.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <numbers>
#include <optional>
#include <variant>
#include <vector>

namespace uiui::detail {

// The browser host's reading of the page's wheel and Safari gesture events as the window scene's scroll
// and transform input (UIKit's HID scroll and transform events). A page does not say which device scrolls,
// has no scroll phases and delivers the system's inertia as more wheel events, so every rule here is a
// heuristic of the browser host, not a UIKit fact. Times are the events' own (Event.timeStamp, the input's
// time on the page's clock), not the times the page handles them: the pan's velocity is the ratio of the
// last two samples, and events the page handles together would otherwise give it near-zero intervals.  -
// Type. A wheel event in lines (deltaMode 1) or pages (2) is a discrete scroll of a mouse without a touch
// surface: a line is `pointsPerLine` (16) points and a page the canvas's height. A wheel event in pixels
// (deltaMode 0) is continuous (a trackpad's) when a delta is fractional or its legacy wheelDelta is not a
// multiple of 120, and discrete otherwise (a notched wheel: integral deltas, wheelDelta in 120ths). Within
// a continuous sequence a pixel event stays continuous whatever its values: Chrome derives a trackpad's
// wheelDelta from its delta (three times it, 40 pixels a tick in Chromium's macOS event builder; not yet
// confirmed by a `?wheelLog` recording), so a 40-point step can look like a notch, and taking it for one
// would end the trackpad's scroll and animate the step as a wheel's. A page's delta is how far the page
// would scroll; the frame's is how far the content follows, its negation. An event without a delta changes
// nothing. - Pinch. A wheel event with the Control key down is a trackpad pinch (browsers other than
// Safari report one so): it multiplies the pinch's scale by exp(-deltaY / 100), and the frame carries the
// change of the transform event's accumulated scale value for that scale. While a Safari gesture is in
// progress Control wheel events are dropped. - Safari gestures. gesturestart, gesturechange and gestureend
// carry the gesture's scale and rotation (in degrees, clockwise positive) since its start; they become the
// scale and rotation components of the transform event, in its phases (rotation in radians,
// counterclockwise positive). - Phases. The first event of a sequence begins it (a continuous one begins
// in place and changes by the event's delta) and the next ones change it; a sequence ends when no event
// came for `pause` (`tick`), or when an event of another type or input arrives. The pause is longer than
// the 0.13 s after which an ended pan drops its velocity: content that stood still for the pause is not
// thrown when the end arrives. - Inertia. UIKit follows no system momentum: its scroll view decelerates by
// itself from the drag's velocity. The system's inertia is a smooth exponential decay at the display's
// tick cadence whose factor per 1/120 s lies between `inertiaStepFactorMinimum` (0.93) and
// `inertiaStepFactorMaximum` (0.992), perturbed by whole-pixel remainder rounding and by browser
// Event.timeStamp quantization or IPC jitter (1 ms rounding in Safari without cross-origin isolation, and
// millisecond jitter or coalesced multi-tick events in Chromium). Intervals shorter than
// `coalesceInterval` (2 ms) coalesce into the preceding sample, and the last `inertiaSteps` (10) intervals
// snap to integer multiples of the window's display tick (`inertiaTickJitter`, 3.5 ms) before fitting
// cumulative travel to `c0 + v0 * (exp(slope * t) - 1) / slope` by least squares. When every cumulative
// position lies within `inertiaCumulativeResidual` (0.55 px, scaled for diagonal axes) and every event's
// delta within `inertiaRounding` (1 px) of the fit, the window decays to at most
// `inertiaTotalFactorMaximum` (0.9) with a per-tick drop of at least `inertiaMinimumTickDrop` (1.5 px) and
// an end speed of at least `inertiaMinimumSpeed` (360 pt/s, above the scroll view's 250 pt/s in-bounds
// release threshold), the scroll ends at that event and the remaining decay is swallowed; inside the
// content range a slower inertia is followed to its end so it does not stop abruptly. When the scrolled
// view already resists past an edge in the event's direction (`Wheel::overscrolled`), where
// `_endPanNormal:` always bounces back regardless of speed, gentler decays
// (`inertiaOverscrollMinimumSpeed` 120 pt/s, `inertiaOverscrollMinimumTickDrop` 0.3 px) also end the
// scroll so system momentum does not hold the rubber band out. Swallowing stops, and the next event begins
// a new scroll, when an event moves more than 15 % plus `inertiaDeviation` (1.5) points beyond the fit's
// prediction over `max(gap, tickDuration)`, the direction or type changes, or no event came for
// `momentumGap` (0.06 s).
class WheelEventInterpreter {
    public:
    static constexpr double pointsPerLine = 16;
    static constexpr double pause = 0.14;
    static constexpr double coalesceInterval = 0.002;
    static constexpr int inertiaSteps = 10;
    static constexpr double inertiaTickJitter = 0.0035;
    static constexpr double inertiaStepFactorMinimum = 0.93;
    static constexpr double inertiaStepFactorMaximum = 0.992;
    static constexpr double inertiaTotalFactorMaximum = 0.9;
    static constexpr double inertiaMinimumSpeed = 360;
    static constexpr double inertiaOverscrollMinimumSpeed = 120;
    static constexpr double inertiaMinimumTickDrop = 1.5;
    static constexpr double inertiaOverscrollMinimumTickDrop = 0.3;
    static constexpr double inertiaRounding = 1;
    static constexpr double inertiaCumulativeResidual = 0.55;
    static constexpr double inertiaDeviation = 1.5;
    static constexpr double momentumGap = 0.06;

    // DOM WheelEvent.deltaMode.
    enum class DeltaMode { Pixel = 0, Line = 1, Page = 2 };

    struct Wheel {
        ipr::Point location;
        ipr::Point delta;
        DeltaMode mode = DeltaMode::Pixel;
        // The legacy wheelDeltaX and wheelDeltaY, zero when the page does not report them.
        ipr::Point wheelDelta;
        bool controlKey = false;
        uint32_t modifiers = 0;
        // The event's time (Event.timeStamp), in seconds.
        double timestamp = 0;
        // The canvas's height in points, a page's extent.
        double pageHeight = 0;
        // Whether the scrolled view already resists past its edge in this event's direction.
        bool overscrolled = false;
    };

    enum class GesturePhase { Start, Change, End };

    struct Gesture {
        GesturePhase phase = GesturePhase::Start;
        ipr::Point location;
        // GestureEvent.scale and GestureEvent.rotation (degrees, clockwise positive).
        double scale = 1;
        double rotation = 0;
        uint32_t modifiers = 0;
        double timestamp = 0;
    };

    using Frame = std::variant<ScrollFrame, TransformFrame>;

    // The accumulated scale value of a transform event whose scale is `scale`: 1 + s for s >= 0 and
    // 1 / (1.9 (-s)^1.1 + 1) for s < 0, inverted.
    static double transformScaleValueForScale(double scale) {
        if (!(scale > 0)) {
            return 0;
        }
        if (scale >= 1) {
            return scale - 1;
        }
        return -std::pow((1 / scale - 1) / 1.9, 1 / 1.1);
    }

    // Whether a pixel wheel event, taken alone, is a continuous scroll.
    static bool isContinuous(const Wheel &wheel) {
        if (wheel.mode != DeltaMode::Pixel) {
            return false;
        }
        const auto fractional = [](double value) { return value != std::trunc(value); };
        if (fractional(wheel.delta.x) || fractional(wheel.delta.y)) {
            return true;
        }
        const auto notched = [](double value) { return value != 0 && std::fmod(std::abs(value), 120) == 0; };
        return !(notched(wheel.wheelDelta.x) || notched(wheel.wheelDelta.y));
    }

    // The frames of one wheel event.
    std::vector<Frame> wheel(const Wheel &wheel) {
        std::vector<Frame> frames;
        const double gap = wheel.timestamp - lastEventTime_;
        if (gap >= pause) {
            endScroll(frames, wheel.timestamp);
            endPinch(frames, wheel.timestamp);
            suppressing_ = false;
        }
        if (wheel.controlKey) {
            if (gestureActive_) {
                return frames;
            }
            endScroll(frames, wheel.timestamp);
            suppressing_ = false;
            TransformFrame frame;
            frame.location = wheel.location;
            frame.timestamp = wheel.timestamp;
            frame.modifiers = wheel.modifiers;
            frame.scalePhase = pinching_ ? InputPhase::Changed : InputPhase::Began;
            if (!pinching_) {
                pinchScale_ = 1;
                pinchValue_ = 0;
            }
            pinching_ = true;
            pinchScale_ *= std::exp(-wheel.delta.y / 100);
            const double value = transformScaleValueForScale(pinchScale_);
            frame.scaleDelta = value - pinchValue_;
            pinchValue_ = value;
            lastPinch_ = frame;
            lastEventTime_ = wheel.timestamp;
            frames.push_back(frame);
            return frames;
        }
        endPinch(frames, wheel.timestamp);
        if (wheel.delta.x == 0 && wheel.delta.y == 0) {
            lastEventTime_ = std::max(lastEventTime_, wheel.timestamp);
            return frames;
        }
        const bool continuousSequence = (scrolling_ && scrollContinuous_) || suppressing_;
        const bool continuous =
            isContinuous(wheel) || (wheel.mode == DeltaMode::Pixel && continuousSequence && gap < pause);
        double scale = 1;
        if (wheel.mode == DeltaMode::Line) {
            scale = pointsPerLine;
        } else if (wheel.mode == DeltaMode::Page) {
            scale = wheel.pageHeight;
        }
        ScrollFrame frame;
        frame.location = wheel.location;
        frame.delta = {-wheel.delta.x * scale, -wheel.delta.y * scale};
        frame.timestamp = wheel.timestamp;
        frame.modifiers = wheel.modifiers;
        frame.source = continuous ? ScrollSource::Trackpad : ScrollSource::Mouse;
        frame.hasDigitizerSurface = continuous;
        lastEventTime_ = std::max(lastEventTime_, wheel.timestamp);
        if (scrolling_ && scrollContinuous_ != continuous) {
            endScroll(frames, wheel.timestamp);
        }
        const double magnitude = std::hypot(frame.delta.x, frame.delta.y);
        if (suppressing_) {
            const bool sameDirection = sameSign(frame.delta, lastDelta_);
            const double predicted =
                std::exp(inertia_.intercept + inertia_.slope * (wheel.timestamp - inertia_.origin));
            const double interval = std::max(gap, inertia_.tickDuration);
            const bool departs = magnitude > predicted * interval * 1.15 + inertiaDeviation;
            if (!continuous || gap >= momentumGap || !sameDirection || departs) {
                suppressing_ = false;
            } else {
                lastDelta_ = frame.delta;
                return frames;
            }
        }
        frame.phase = scrolling_ ? InputPhase::Changed : InputPhase::Began;
        if (!scrolling_ && continuous) {
            // A continuous Began only places the pan; the page's first event already moved, so the
            // sequence begins in place and changes by its delta.
            auto began = frame;
            began.delta = {};
            frames.push_back(began);
            frame.phase = InputPhase::Changed;
        }
        if (!scrolling_) {
            samples_.clear();
            if (continuous) {
                samples_.push_back({wheel.timestamp, {}});
            }
        } else if (continuous) {
            if (samples_.empty()) {
                samples_.push_back({wheel.timestamp, {}});
            } else {
                const double dt = wheel.timestamp - samples_.back().timestamp;
                if (dt < coalesceInterval) {
                    if (samples_.size() == 1) {
                        samples_.front().timestamp = std::max(samples_.front().timestamp, wheel.timestamp);
                    } else if (sameSign(frame.delta, samples_.back().delta)) {
                        samples_.back().delta.x += frame.delta.x;
                        samples_.back().delta.y += frame.delta.y;
                        samples_.back().timestamp = std::max(samples_.back().timestamp, wheel.timestamp);
                    } else {
                        samples_.clear();
                        samples_.push_back({wheel.timestamp, {}});
                    }
                } else {
                    samples_.push_back({wheel.timestamp, frame.delta});
                    while (samples_.size() > static_cast<size_t>(inertiaSteps) + 1) {
                        samples_.pop_front();
                    }
                }
            }
        }
        scrolling_ = true;
        scrollContinuous_ = continuous;
        lastScroll_ = frame;
        lastDelta_ = frame.delta;
        frames.push_back(frame);
        if (continuous) {
            if (const auto fit = inertiaFit(wheel.overscrolled)) {
                inertia_ = *fit;
                endScroll(frames, wheel.timestamp);
                suppressing_ = true;
            }
        }
        return frames;
    }

    // The frames of one Safari gesture event.
    std::vector<Frame> gesture(const Gesture &gesture) {
        std::vector<Frame> frames;
        endScroll(frames, gesture.timestamp);
        endPinch(frames, gesture.timestamp);
        suppressing_ = false;
        TransformFrame frame;
        frame.location = gesture.location;
        frame.timestamp = gesture.timestamp;
        frame.modifiers = gesture.modifiers;
        InputPhase phase = InputPhase::Changed;
        if (gesture.phase == GesturePhase::Start) {
            phase = InputPhase::Began;
            gestureValue_ = 0;
            gestureRotation_ = 0;
        } else if (gesture.phase == GesturePhase::End) {
            phase = InputPhase::Ended;
        }
        gestureActive_ = gesture.phase != GesturePhase::End;
        const double value = transformScaleValueForScale(gesture.scale);
        const double rotation = -gesture.rotation * std::numbers::pi / 180;
        frame.scalePhase = phase;
        frame.scaleDelta = value - gestureValue_;
        frame.rotationPhase = phase;
        frame.rotationDelta = rotation - gestureRotation_;
        gestureValue_ = value;
        gestureRotation_ = rotation;
        frames.push_back(frame);
        return frames;
    }

    // The frames that end a sequence no event came for during `pause`, for the host's display update at
    // `time`.
    std::vector<Frame> tick(double time) {
        std::vector<Frame> frames;
        if (time - lastEventTime_ >= pause) {
            endScroll(frames, time);
            endPinch(frames, time);
            suppressing_ = false;
        }
        return frames;
    }

    // Whether a sequence waits for its end from `tick`.
    bool isActive() const {
        return scrolling_ || pinching_ || suppressing_;
    }

    // Forgets every sequence without ending it (the host cancels its input).
    void cancel() {
        scrolling_ = false;
        suppressing_ = false;
        pinching_ = false;
        gestureActive_ = false;
        samples_.clear();
    }

    private:
    // An exponential speed, in points per second: exp(intercept + slope (t - origin)).
    struct InertiaFit {
        double origin = 0;
        double intercept = 0;
        double slope = 0;
        double tickDuration = 1.0 / 120;
    };

    struct Sample {
        double timestamp = 0;
        ipr::Point delta;
    };

    static bool sameSign(ipr::Point delta, ipr::Point previous) {
        const auto same = [](double a, double b) { return a == 0 || b == 0 || (a > 0) == (b > 0); };
        return same(delta.x, previous.x) && same(delta.y, previous.y);
    }

    // The decay of the last `inertiaSteps` intervals of the scroll when it is the system's inertia's: snapped
    // to integer multiples of the display tick so Event.timeStamp quantization and coalescing do not perturb
    // speeds, fitted by least squares on cumulative travel `c0 + v0 * (exp(slope * t) - 1) / slope` (where
    // whole-pixel remainder rounding stays bounded by half a pixel at every sample), decaying by a factor per
    // 1/120 s in `[inertiaStepFactorMinimum, inertiaStepFactorMaximum]` and at most
    // `inertiaTotalFactorMaximum` over the window.
    std::optional<InertiaFit> inertiaFit(bool overscrolled) const {
        if (samples_.size() < static_cast<size_t>(inertiaSteps) + 1) {
            return std::nullopt;
        }
        std::array<double, inertiaSteps> intervals{};
        std::array<double, inertiaSteps> magnitudes{};
        ipr::Point direction{};
        ipr::Point totalDelta{};
        for (int index = 0; index < inertiaSteps; ++index) {
            const auto &previous = samples_[static_cast<size_t>(index)];
            const auto &sample = samples_[static_cast<size_t>(index + 1)];
            const double dt = sample.timestamp - previous.timestamp;
            const double magnitude = std::hypot(sample.delta.x, sample.delta.y);
            if (!(dt >= coalesceInterval && dt < momentumGap) || !(magnitude > 0) ||
                !sameSign(sample.delta, direction)) {
                return std::nullopt;
            }
            if (direction.x == 0) {
                direction.x = sample.delta.x;
            }
            if (direction.y == 0) {
                direction.y = sample.delta.y;
            }
            totalDelta.x += sample.delta.x;
            totalDelta.y += sample.delta.y;
            intervals[static_cast<size_t>(index)] = dt;
            magnitudes[static_cast<size_t>(index)] = magnitude;
        }
        auto sorted = intervals;
        std::sort(sorted.begin(), sorted.end());
        const double baseTick = sorted[inertiaSteps / 4];
        std::array<int, inertiaSteps> counts{};
        std::array<int, inertiaSteps + 1> ticks{};
        for (int index = 0; index < inertiaSteps; ++index) {
            const long rounded = std::lround(intervals[static_cast<size_t>(index)] / baseTick);
            if (rounded > 4) {
                return std::nullopt;
            }
            const int count = std::max(1, static_cast<int>(rounded));
            counts[static_cast<size_t>(index)] = count;
            ticks[static_cast<size_t>(index + 1)] = ticks[static_cast<size_t>(index)] + count;
        }
        const double origin = samples_.front().timestamp;
        const double span = samples_.back().timestamp - origin;
        const double tickDuration = span / ticks.back();
        if (!(tickDuration >= 1.0 / 260 && tickDuration <= 1.0 / 25)) {
            return std::nullopt;
        }
        for (int index = 1; index <= inertiaSteps; ++index) {
            const double expected = ticks[static_cast<size_t>(index)] * tickDuration;
            if (std::abs((samples_[static_cast<size_t>(index)].timestamp - origin) - expected) >
                inertiaTickJitter) {
                return std::nullopt;
            }
        }
        const double totalMagnitude = std::hypot(totalDelta.x, totalDelta.y);
        const double axisScale =
            totalMagnitude > 0 ? (std::abs(totalDelta.x) + std::abs(totalDelta.y)) / totalMagnitude : 1.0;
        const double rounding = inertiaRounding * axisScale;
        std::array<double, inertiaSteps> perTick{};
        std::array<double, inertiaSteps + 1> times{};
        std::array<double, inertiaSteps + 1> cumulative{};
        for (int index = 0; index < inertiaSteps; ++index) {
            const size_t i = static_cast<size_t>(index);
            perTick[i] = magnitudes[i] / counts[i];
            if (index > 0 && perTick[i] > perTick[i - 1] + rounding + 1e-6) {
                return std::nullopt;
            }
            times[i + 1] = ticks[i + 1] * tickDuration;
            cumulative[i + 1] = cumulative[i] + magnitudes[i];
        }

        struct FitCandidate {
            double error = 1e30;
            double startSpeed = 0;
            double offset = 0;
            std::array<double, inertiaSteps + 1> basis{};
        };

        const auto evaluateSlope = [&](double slope) {
            FitCandidate candidate;
            const double count = inertiaSteps + 1;
            double sumB = 0;
            double sumC = 0;
            double sumBB = 0;
            double sumBC = 0;
            for (size_t index = 0; index <= static_cast<size_t>(inertiaSteps); ++index) {
                const double t = times[index];
                const double phi = std::abs(slope) < 1e-6 ? t : (std::exp(slope * t) - 1) / slope;
                candidate.basis[index] = phi;
                sumB += phi;
                sumC += cumulative[index];
                sumBB += phi * phi;
                sumBC += phi * cumulative[index];
            }
            const double denominator = count * sumBB - sumB * sumB;
            if (!(denominator > 0)) {
                return candidate;
            }
            candidate.startSpeed = (count * sumBC - sumB * sumC) / denominator;
            candidate.offset = (sumC - candidate.startSpeed * sumB) / count;
            double squaredError = 0;
            for (size_t index = 0; index <= static_cast<size_t>(inertiaSteps); ++index) {
                const double residual =
                    cumulative[index] - (candidate.offset + candidate.startSpeed * candidate.basis[index]);
                squaredError += residual * residual;
            }
            candidate.error = squaredError;
            return candidate;
        };
        constexpr int gridCount = 33;
        constexpr double minimumSearchSlope = -36;
        constexpr double maximumSearchSlope = 12;
        int bestGrid = 0;
        double bestError = 1e30;
        for (int index = 0; index < gridCount; ++index) {
            const double slope =
                minimumSearchSlope + (maximumSearchSlope - minimumSearchSlope) * index / (gridCount - 1);
            const double error = evaluateSlope(slope).error;
            if (error < bestError) {
                bestError = error;
                bestGrid = index;
            }
        }
        double low = minimumSearchSlope +
                     (maximumSearchSlope - minimumSearchSlope) * std::max(0, bestGrid - 1) / (gridCount - 1);
        double high = minimumSearchSlope + (maximumSearchSlope - minimumSearchSlope) *
                                               std::min(gridCount - 1, bestGrid + 1) / (gridCount - 1);
        const double golden = (std::sqrt(5.0) - 1) * 0.5;
        double probe1 = high - golden * (high - low);
        double probe2 = low + golden * (high - low);
        double error1 = evaluateSlope(probe1).error;
        double error2 = evaluateSlope(probe2).error;
        for (int step = 0; step < 18; ++step) {
            if (error1 < error2) {
                high = probe2;
                probe2 = probe1;
                error2 = error1;
                probe1 = high - golden * (high - low);
                error1 = evaluateSlope(probe1).error;
            } else {
                low = probe1;
                probe1 = probe2;
                error1 = error2;
                probe2 = low + golden * (high - low);
                error2 = evaluateSlope(probe2).error;
            }
        }
        const double slope = 0.5 * (low + high);
        const auto best = evaluateSlope(slope);
        if (!(best.startSpeed > 0 && slope < 0)) {
            return std::nullopt;
        }
        const double factor = std::exp(slope / 120);
        const double total = std::exp(slope * span);
        const double endSpeed = best.startSpeed * total;
        const double tickDrop = (best.startSpeed - endSpeed) * tickDuration;
        const double minimumSpeed = overscrolled ? inertiaOverscrollMinimumSpeed : inertiaMinimumSpeed;
        const double minimumDrop = overscrolled ? inertiaOverscrollMinimumTickDrop : inertiaMinimumTickDrop;
        if (factor < inertiaStepFactorMinimum || factor > inertiaStepFactorMaximum ||
            total > inertiaTotalFactorMaximum || endSpeed < minimumSpeed || tickDrop < minimumDrop) {
            return std::nullopt;
        }
        for (size_t index = 0; index <= static_cast<size_t>(inertiaSteps); ++index) {
            const double residual =
                std::abs(cumulative[index] - (best.offset + best.startSpeed * best.basis[index]));
            if (residual > inertiaCumulativeResidual * axisScale) {
                return std::nullopt;
            }
        }
        for (int index = 0; index < inertiaSteps; ++index) {
            const size_t i = static_cast<size_t>(index);
            const double predictedStep = best.startSpeed * (best.basis[i + 1] - best.basis[i]);
            if (std::abs(magnitudes[i] - predictedStep) > rounding * counts[i]) {
                return std::nullopt;
            }
        }
        return InertiaFit{origin, std::log(best.startSpeed), slope, tickDuration};
    }

    void endScroll(std::vector<Frame> &frames, double time) {
        if (!scrolling_) {
            return;
        }
        scrolling_ = false;
        samples_.clear();
        auto end = lastScroll_;
        end.delta = {};
        end.phase = InputPhase::Ended;
        end.timestamp = std::max(time, lastScroll_.timestamp);
        frames.push_back(end);
    }

    void endPinch(std::vector<Frame> &frames, double time) {
        if (!pinching_) {
            return;
        }
        pinching_ = false;
        auto end = lastPinch_;
        end.scaleDelta = 0;
        end.scalePhase = InputPhase::Ended;
        end.timestamp = std::max(time, lastPinch_.timestamp);
        frames.push_back(end);
    }

    double lastEventTime_ = 0;
    // The scroll sequence.
    bool scrolling_ = false;
    bool scrollContinuous_ = false;
    ScrollFrame lastScroll_;
    // The inertia check: the continuous scroll's last speeds, and the swallowed inertia's fit and last delta.
    std::deque<Sample> samples_;
    ipr::Point lastDelta_;
    InertiaFit inertia_;
    bool suppressing_ = false;
    // The Control wheel pinch.
    bool pinching_ = false;
    double pinchScale_ = 1;
    double pinchValue_ = 0;
    TransformFrame lastPinch_;
    // The Safari gesture.
    bool gestureActive_ = false;
    double gestureValue_ = 0;
    double gestureRotation_ = 0;
};

} // namespace uiui::detail
