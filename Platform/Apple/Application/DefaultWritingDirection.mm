//
//  Created by ktiays on 2026/9/27.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Application/Internal/DefaultWritingDirection.h"
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
#else
#import <AppKit/AppKit.h>
#endif

namespace uiui::detail {
bool defaultWritingDirectionIsRightToLeft() {
    return [NSParagraphStyle defaultWritingDirectionForLanguage:nil] == NSWritingDirectionRightToLeft;
}
} // namespace uiui::detail
