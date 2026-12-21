//
//  Created by ktiays on 2026/9/19.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Controllers/ViewController.h"
#include <memory>

NS_ASSUME_NONNULL_BEGIN

// Objective-C++ bridge only. UiUi views and gesture behavior remain C++.
@interface UiUiHostView : NSView

/// YES while the display link is paused because nothing is pending. Input, redraw requests,
/// frame completion and resizes resume it.
@property(nonatomic, readonly, getter=isDisplayLinkPaused) BOOL displayLinkPaused;

/// Drops the renderer's transient GPU resources (texture pool, raster cache, decoded image
/// textures) and requests a redraw. Called automatically under system memory pressure.
- (void)releaseTransientResources;
- (instancetype)init NS_UNAVAILABLE;

- (instancetype)initWithFrame:(NSRect)frame NS_UNAVAILABLE;

- (instancetype)initWithCoder:(NSCoder *)coder NS_UNAVAILABLE;

- (instancetype)initWithFrame:(NSRect)frame rootView:(std::shared_ptr<uiui::View>)root;

/// Makes the controller the content window's root view controller, as on the UIKit host. The
/// controller's view is the root view.
- (instancetype)initWithFrame:(NSRect)frame
           rootViewController:(std::shared_ptr<uiui::ViewController>)controller;

/// The Metal device the host renders with. Encoders of encoded contents (`uiui::EncodedContentView`) are
/// registered on it with `ipr::metal::registerContentEncoder`, their pipelines and textures made on it
/// first. Nil when the host could not create a renderer.
@property(nonatomic, readonly, nullable) id<MTLDevice> device;

- (std::shared_ptr<uiui::View>)rootView;

- (std::shared_ptr<uiui::WindowScene>)windowScene;

- (std::shared_ptr<uiui::Window>)contentWindow;

- (std::shared_ptr<uiui::EventDispatcher>)eventDispatcher;

- (void)renderIfNeeded;

- (void)cancelInput;
@property(nonatomic, readonly) NSUInteger presentedFrameCount;
/// Whether active pointers are cancelled when the application or window resigns active. Default
/// YES. Deterministic input playback disables it so synthetic pointers survive focus changes.
@property(nonatomic, assign) BOOL cancelsInputOnDeactivation;
/// UiUi design (UIKit's pointer is drawn out of process): whether UiUi draws the pointer. While on, the
/// scene's windows show the drawn pointer (`WindowScene::setDrawsPointer`) and the system cursor is hidden
/// over the view through an invisible cursor rectangle. Default NO.
/// The scene's drawn pointer request (`WindowScene::setPrefersDrawnPointer`) sets it.
@property(nonatomic, assign) BOOL drawsPointer;
@end

NS_ASSUME_NONNULL_END
