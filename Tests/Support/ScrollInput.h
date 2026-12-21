//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Events/InputEvents.h"

namespace uiui::testing {
// A trackpad's scroll (continuous) at `location`, `delta` points the content follows.
inline ScrollFrame trackpadScroll(ipr::Point location, ipr::Point delta, double timestamp, InputPhase phase) {
    ScrollFrame frame;
    frame.location = location;
    frame.delta = delta;
    frame.timestamp = timestamp;
    frame.phase = phase;
    frame.source = ScrollSource::Trackpad;
    frame.hasDigitizerSurface = true;
    return frame;
}

// A low-resolution mouse wheel's scroll (discrete).
inline ScrollFrame wheelScroll(ipr::Point location, ipr::Point delta, double timestamp, InputPhase phase) {
    ScrollFrame frame = trackpadScroll(location, delta, timestamp, phase);
    frame.source = ScrollSource::Mouse;
    frame.hasDigitizerSurface = false;
    return frame;
}

// A trackpad pinch's scale component.
inline TransformFrame
pinchTransform(ipr::Point location, double scaleDelta, double timestamp, InputPhase phase) {
    TransformFrame frame;
    frame.location = location;
    frame.timestamp = timestamp;
    frame.scalePhase = phase;
    frame.scaleDelta = scaleDelta;
    return frame;
}

// A trackpad rotation's component, radians counterclockwise.
inline TransformFrame
rotationTransform(ipr::Point location, double rotationDelta, double timestamp, InputPhase phase) {
    TransformFrame frame;
    frame.location = location;
    frame.timestamp = timestamp;
    frame.rotationPhase = phase;
    frame.rotationDelta = rotationDelta;
    return frame;
}
} // namespace uiui::testing
