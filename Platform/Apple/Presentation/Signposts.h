//
//  Created by ktiays on 2026/9/29.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Events/PointerEvent.h"
#include <os/log.h>
#include <os/signpost.h>

namespace uiui::detail {
/// The log the hosts emit their signposts to: display-link ticks, the model update, deferred
/// layout, the frame render or commit, pointer events, deferred frames and scenes. It is in the
/// Points of Interest category, so a Time Profiler, System Trace or Metal System Trace recording
/// shows these intervals next to its samples; IPR emits its encode, commit and GPU intervals under
/// `me.ktiays.IPR`. While no tool records the log, a signpost costs one enabled check.
inline os_log_t signpostLog() {
    static os_log_t log = os_log_create("me.ktiays.UiUi", OS_LOG_CATEGORY_POINTS_OF_INTEREST);
    return log;
}

/// The phase a host's pointer signposts name.
inline const char *pointerPhaseName(PointerPhase phase) {
    switch (phase) {
        case PointerPhase::Began:
            return "began";
        case PointerPhase::Moved:
            return "moved";
        case PointerPhase::Ended:
            return "ended";
        case PointerPhase::Cancelled:
            return "cancelled";
    }
    return "unknown";
}
} // namespace uiui::detail
