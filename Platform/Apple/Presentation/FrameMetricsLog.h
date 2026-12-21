//
//  Created by ktiays on 2026/10/3.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "Platform/Apple/Presentation/LayerOutput.h"
#include "Metal/LayerRenderer.h"
#include "Rendering/FrameMetrics.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>

namespace uiui::detail {
/// Records completed frames into `samples` for the per-second statistics line, when the host keeps
/// one, and prints the renderer's frame and pass records to stderr as IPR_FRAME_LOG and
/// IPR_PASS_LOG ask. `reportsFootprint` ends each frame line with the process's physical
/// footprint (TASK_VM_INFO), the figure the system limits an iOS app by. The handler runs on the
/// thread that renders.
inline void installFrameMetricsHandler(
    ipr::metal::LayerRenderer &renderer, std::shared_ptr<CompletedFrameSamples> samples, bool reportsFootprint
) {
    const bool logsFrames = getenv("IPR_FRAME_LOG") != nullptr;
    const bool logsPasses = getenv("IPR_PASS_LOG") != nullptr;
    if (!samples && !logsFrames && !logsPasses) {
        return;
    }
    renderer.setRecordsFrameMetrics(true);
    auto *target = &renderer;
    renderer.setFrameMetricsHandler(
        [target, samples, logsFrames, logsPasses, reportsFootprint](const ipr::FrameMetrics &metrics) {
            if (samples) {
                samples->record(metrics);
            }
            // `deviceAllocated` is the device's view of every Metal allocation this process holds
            // (pool, atlases, caches, outputs, in-flight retirements), the figure
            // the pool counters undercount.
            if (logsFrames && reportsFootprint) {
                fprintf(
                    stderr,
                    "IPR_FRAME %s deviceAllocated=%llu footprint=%llu\n",
                    ipr::description(metrics).c_str(),
                    (unsigned long long)target->device().currentAllocatedSize,
                    (unsigned long long)FrameStatistics::physicalFootprint()
                );
            } else if (logsFrames) {
                fprintf(
                    stderr,
                    "IPR_FRAME %s deviceAllocated=%llu\n",
                    ipr::description(metrics).c_str(),
                    (unsigned long long)target->device().currentAllocatedSize
                );
            }
            if (logsPasses) {
                for (const auto &line : ipr::passDescriptions(metrics)) {
                    fprintf(stderr, "%s\n", line.c_str());
                }
            }
        }
    );
}
} // namespace uiui::detail
