//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <cstdint>

namespace uiui {

/// Cumulative counts of layout work since the thread started, for measurement. Views are used on
/// their owning thread, so each thread counts its own views; hosts read the main thread's and print
/// the difference per period in `UIUI_STATS`.
struct LayoutStatistics {
    /// Layout passes started outside a pass, by `View::layoutIfNeeded()`.
    uint64_t entries = 0;
    /// Views a layout pass visited, including those that did not need layout.
    uint64_t visits = 0;
    /// Calls of `layoutSubviews` made by layout passes.
    uint64_t layoutSubviewsCalls = 0;
    /// Evaluations of a view's safe area insets, including those a query makes of its superviews.
    uint64_t safeAreaComputations = 0;
    /// Subviews a pass skipped because nothing they depend on changed.
    uint64_t skippedSubviews = 0;
    /// `UIUI_LAYOUT_VERIFY`: safe areas, margins and subview orders a pass left different from an
    /// uncached computation, on views the next pass would not visit.
    uint64_t verificationFailures = 0;
};

LayoutStatistics &layoutStatistics();

/// Whether each outermost layout pass verifies its subtree against uncached computations. On when
/// `UIUI_LAYOUT_VERIFY=1`; tests turn it on.
bool layoutVerificationEnabled();

void setLayoutVerificationEnabled(bool enabled);

} // namespace uiui
