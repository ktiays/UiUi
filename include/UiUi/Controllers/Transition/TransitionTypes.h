//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

namespace uiui {
// UIModalPresentationStyle. Automatic resolves to FormSheet. PageSheet and FormSheet are sheets
// (UISheetPresentationController, page or form sizing); Popover is not built yet.
enum class PresentationStyle { Automatic, FullScreen, PageSheet, FormSheet, OverFullScreen, Custom };

// The status bar's content color, as UIStatusBarStyle. Default is dark content in the light
// appearance and light content in the dark one.
enum class StatusBarStyle { Default, LightContent, DarkContent };
enum class TransitionOperation { Present, Dismiss, Replace, Push, Pop };
enum class TransitionKey { From, To };
enum class TransitionState { Preparing, Running, Interactive, Finishing, Cancelling, Completed };
enum class AppearanceState { Disappeared, Appearing, Appeared, Disappearing };
} // namespace uiui
