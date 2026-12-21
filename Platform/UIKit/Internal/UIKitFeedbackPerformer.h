//
//  Created by ktiays on 2026/10/6.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#import <UIKit/UIKit.h>
#include "UiUi/Feedback/FeedbackGenerator/FeedbackPerformer.h"

namespace uiui::detail {
FeedbackPerformerProvider makeUIKitFeedbackPerformerProvider(UIView *_Nullable hostView);
} // namespace uiui::detail
