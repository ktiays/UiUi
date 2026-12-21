//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Scene/Layer.h"

namespace uiui::detail {

// The scalar parts of UIScrollView's scrolling, one function per UIKit method. The native methods read
// the scroll view's instance variables; these take them as arguments. Offsets are in points, time
// intervals in milliseconds and velocities in points per millisecond, as UIKit uses internally; public
// ScrollView velocities and timestamps use points per second and seconds.

enum class PagingDirection { None, Decreasing, Increasing };

// Rounds to the screen's pixel grid as UIScrollView rounds to its _accuracy at each use. A scale of
// zero leaves the value unrounded.
double roundToPixel(double value, double scale);

double rubberBandOffsetWithoutDecorationForOffset(
    double offset, double maxOffset, double minOffset, double range, bool &outside
);

// The offset a resisted offset came from.
double
offsetWithoutDecorationForRubberBandOffset(double offset, double maxOffset, double minOffset, double range);

// One deceleration step without bounces, the travel scaled by the fast-scroll multiplier; the offset stops
// at the ends.
void getStandardDecelerationOffset(
    double &offset,
    double timeInterval,
    double min,
    double max,
    double decelerationFactor,
    double decelerationLnFactor,
    double &velocity,
    double fastScrollMultiplier
);

// One deceleration step with bounces. Inside the range the travel is scaled by the fast-scroll multiplier;
// a step that crosses an end is split at the crossing and the rest resisted outside. Running outside, or
// ending at least half a point outside, ends the fast-scroll acceleration. Returns whether the offset ends
// at least half a point outside the range.
bool getBouncingDecelerationOffset(
    double &offset,
    double timeInterval,
    double lastUpdateOffset,
    double min,
    double max,
    double decelerationFactor,
    double decelerationLnFactor,
    double &velocity,
    unsigned &fastScrollCount,
    double &fastScrollMultiplier
);

// Each axis springs toward its page once per whole millisecond, quantized to `accuracy` (the screen
// scale), a stalled offset moving one pixel. An axis finishes on its page when it settles near it, or when
// it crosses the page in its direction slower than 0.1 points per millisecond; finishing clears the
// direction. Returns whether both axes finished.
bool getPagingDecelerationOffset(
    ipr::Point &offset,
    double timeInterval,
    ipr::Point &velocity,
    ipr::Point pageDecelerationTarget,
    PagingDirection &horizontalDirection,
    PagingDirection &verticalDirection,
    double pagingSpringPull,
    double pagingFriction,
    double accuracy
);

} // namespace uiui::detail
