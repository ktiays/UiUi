<!--
Created by ktiays on 2026/11/18.
Copyright (c) 2026 ktiays. All rights reserved.
-->

# KitGallery for Android

The iOS gallery (`Darwin/KitGalleryIOS/Gallery`) running natively on Android 8.0 (API 26) or later: UiUi compiled with the Android NDK (`arm64-v8a`) and rendered by IPR's Vulkan backend (`IPRVulkan`) into a full-screen edge-to-edge `SurfaceView`.

## Build and run

On first build, CMake automatically fetches IPR into `External/IPR` (or pass `-DUIUI_IPR_SOURCE_DIR=/path/to/IPR` in Gradle CMake arguments to use a local checkout). Build and install on a connected Android device from `KitGallery/Android`:

```sh
cd KitGallery/Android
gradle assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb shell am start -n me.ktiays.kitgallery/.MainActivity
```

To bundle Khronos Vulkan Validation Layers into a Debug APK for validation runs:

```sh
gradle assembleDebug -PiprValidationLayers="/path/to/vulkan-validation/android-binaries"
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb shell am start -W -n me.ktiays.kitgallery/.MainActivity --ez validation true
```

Release build:

```sh
gradle assembleRelease
```

## Launch intent extras

- `--es component "<name>"`: opens that component's page directly (for example `--es component "Visual Effect"`, `--es component "Control & Flex"`). Because `MainActivity` uses `singleTop` launch mode, sending a new `am start` intent while the app is running switches directly to the requested component page.
- `--es alert "<sample>"`: opens the Alert page and presents the named `AlertController` sample (for example `--es alert "Two Actions"`).
- `--es appearance "light"|"dark"`: overrides the system Light/Dark appearance.
- `--ez validation true`: enables `VK_LAYER_KHRONOS_validation` on Debug builds when validation layers are packaged.

## Architecture

- **`cmake/Android.cmake`**: builds `UiUiAndroid` (`Platform/Android/UiUiAndroidHost.cpp`) and the `libKitGalleryAndroid.so` shared library (`16 KB` ELF page-aligned for Android 15+). `UiUi.resources` (pruned to the SF Symbols referenced by UiUi and KitGallery at `regular`, `medium`, and `semibold` weights) and `KitGallery.resources` are embedded directly into static storage and read without runtime decompression or heap copies.
- **`Platform/Android`**:
  - `UiUiHostView` (`SurfaceView` + `Choreographer.FrameCallback`) drives frame updates on the Android UI thread, pausing its `Choreographer` callback whenever no redraw, pending GPU luma readback, or scene animation is active, and resuming on input, redraw requests, inset changes, or surface events.
  - Edge-to-edge `WindowInsets` (`systemBars | displayCutout`) and `RoundedCorner` radii map to `WindowScene` safe area insets and display corners in points (`px / density`); status bar and navigation bar icon contrast tracks `WindowScene::preferredStatusBarStyle()`, and system navigation bar visibility follows `WindowScene::prefersHomeIndicatorAutoHidden()`.
  - Multi-touch (including batched historical touch samples for accurate scroll and gesture velocity), stylus, hover, and scroll-wheel events translate from `MotionEvent` into UiUi digitizer frames.
  - `FeedbackPerformerProvider` maps UiUi impact, selection, notification, canvas, and click feedback generators to Android `HapticFeedbackConstants`.
  - System Back (`onBackPressed`) dismisses presented alerts/modals or pops the active `NavigationController` stack before exiting the Activity.
- **Platform services**:
  - **Text** (`Typeset/Platform/Android`): Android `Typeface` (variable weight 100–900 and italic), `TextPaint` linear subpixel measurement, ICU `BreakIterator` grapheme and word segmentation, and `Canvas.drawTextRun` HarfBuzz bidirectional shaping, locked via `AndroidBitmap_lockPixels` as premultiplied BGRA8.
  - **Vector symbols** (`Platform/Android/Images/PathRasterizer.cpp`): rasterized into `Bitmap.Config.ALPHA_8` surfaces through Android `Path` and `Canvas`.
  - **Image decoding** (`Platform/Android/Images/ImageDecoder.cpp`): native NDK `AImageDecoder` on Android 11+ (API 30+), falling back to `BitmapFactory` on API 26–29.
