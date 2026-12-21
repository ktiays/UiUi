//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#import "GalleryHostViewController.h"
#import "Platform/UIKit/include/UiUiHostView.h"
#include "KitGallery/Darwin/KitGallery/Gallery/GalleryScene.h"
#include "KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryListViewController.h"
#include "KitGallery/Darwin/KitGallery/Components/Alert/AlertDemo.h"

namespace {
std::optional<size_t> launchComponent() {
    NSArray<NSString *> *arguments = NSProcessInfo.processInfo.arguments;
    const NSUInteger index = [arguments indexOfObject:@"-component"];
    if (index == NSNotFound || index + 1 >= arguments.count) {
        return std::nullopt;
    }
    const std::string_view name = arguments[index + 1].UTF8String;
    for (size_t component = 0; component < galleryComponentCount(); ++component) {
        if (galleryComponentName(component) == name) {
            return component;
        }
    }
    return std::nullopt;
}

// `-alert <sample>`: presents the Alert page's sample of that name (`alertDemoSamples`).
// Combine with `-component Alert` to display it over the Alert page.
const AlertDemoSample *launchAlertSample() {
    NSArray<NSString *> *arguments = NSProcessInfo.processInfo.arguments;
    const NSUInteger index = [arguments indexOfObject:@"-alert"];
    if (index == NSNotFound || index + 1 >= arguments.count) {
        return nullptr;
    }
    const std::string_view name = arguments[index + 1].UTF8String;
    for (const auto &sample : alertDemoSamples()) {
        if (sample.name == name) {
            return &sample;
        }
    }
    return nullptr;
}
} // namespace

@implementation GalleryHostViewController {
    std::shared_ptr<uiui::ViewController> _galleryRoot;
    bool _presentedAlertSample;
}

- (UIStatusBarStyle)preferredStatusBarStyle {
    return [(UiUiHostView *)self.view preferredStatusBarStyle];
}

- (BOOL)prefersHomeIndicatorAutoHidden {
    return [(UiUiHostView *)self.view prefersHomeIndicatorAutoHidden];
}

- (void)loadView {
    _galleryRoot = makeGallerySplitViewController(launchComponent());
    self.view = [[UiUiHostView alloc] initWithFrame:UIScreen.mainScreen.bounds
                                 rootViewController:_galleryRoot];
}

- (void)viewDidLoad {
    [super viewDidLoad];
    // The Pointer page's lock request reaches UIKit through prefersPointerLocked.
    __weak GalleryHostViewController *weakSelf = self;
    ((UiUiHostView *)self.view).pointerLockPreferenceDidChange = ^{
      if (@available(iOS 14.0, *)) {
          [weakSelf setNeedsUpdateOfPrefersPointerLocked];
      }
    };
}

- (BOOL)prefersPointerLocked {
    return ((UiUiHostView *)self.view).prefersPointerLocked;
}

- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    if (const auto sample = launchAlertSample(); sample && _galleryRoot && !_presentedAlertSample) {
        _presentedAlertSample = true;
        const auto root = _galleryRoot;
        dispatch_after(
            dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.6 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
              presentDemoAlert(root, *sample, {});
            }
        );
    }
}

@end
