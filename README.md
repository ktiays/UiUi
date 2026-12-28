# UiUi

![UiUi controls with Liquid Glass lenses lifted on the tab bar, switch, and slider](Documentation/Images/UiUi.webp)

**UiUi** is a UIKit-style cross-platform C++20 UI framework in namespace `uiui`, bringing UIKit's programming model, interaction feel, and visual craft to **iOS, macOS, Android, Windows, and the Web**.

Designed around UIKit's familiar architecture — views, view controllers, responder chains, gesture arbitration, spring-driven animations, Dynamic Type, trait propagation, and glass/vibrancy materials — UiUi pairs directly with [IPR](https://github.com/ktiays/IPR) for layer-tree GPU rendering (Metal, Vulkan, WebGPU, and WebGL 2) with no intermediate rendering abstraction:

- **UIKit-shaped hierarchy & navigation**: `View`, `Window`, `WindowScene`, `ViewController`, `NavigationController`, `SplitViewController`, `SheetPresentationController`, `AlertController`, and `CollectionView` (flow, compositional, list, and diffable data sources).
- **Native-feeling controls & materials**: `Button`, `Switch`, `Slider`, `Stepper`, `SegmentedControl`, `TabBar`, `PageControl`, `PickerView`, `ScrollView`, `ContextMenuInteraction`, `PointerInteraction`, `FlexInteraction`, `LiquidLens`, and `VisualEffectView` (blur, vibrancy, and glass effects).
- **Fluid motion & gesture arbitration**: UIKit-style multi-touch and pointer routing, gesture recognizer failure dependencies and exclusions, in-process spring animations, and rubber-band scroll physics.
- **Cross-platform hosts & gallery**: ships with `KitGallery` running the same C++ UI across AppKit (macOS), UIKit (iOS), Android (Vulkan), Win32 (Windows, WebGPU via Dawn), and WebAssembly (WebGPU / WebGL 2).

## Dependencies and quick start

UiUi depends on [IPR](https://github.com/ktiays/IPR) for layer-tree rendering. You only need to clone UiUi — the build fetches IPR automatically into the git-ignored `External/IPR` directory on first configure:

```sh
git clone https://github.com/ktiays/UiUi.git
cd UiUi
cmake -S . -B .build/debug -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=OFF -DUIUI_BUILD_APPKIT=OFF
cmake --build .build/debug
ctest --test-dir .build/debug --output-on-failure
```

Release build and tests:

```sh
cmake -S . -B .build/release -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DUIUI_BUILD_APPKIT=OFF
cmake --build .build/release
ctest --test-dir .build/release --output-on-failure
```

On Windows, configure with `-DIPR_WEBGPU=ON` and a native Windows Dawn package (`-DDawn_DIR=<dawn>/lib/cmake/Dawn`); see [Documentation/Windows.md](Documentation/Windows.md).

### Managing the IPR dependency

- **Automatic fetch (default)**: CMake, Xcode (`KitGallery.xcodeproj`), Android Gradle, and `script/web/build.py` all look for IPR at `External/IPR` and invoke `script/fetch_ipr.py` automatically when it is absent (shallow clone of `https://github.com/ktiays/IPR.git`, branch `main`).
- **Manual fetch or update**:
  ```sh
  python3 script/fetch_ipr.py            # fetch External/IPR if missing
  python3 script/fetch_ipr.py --update   # update External/IPR to latest ref
  ```
- **Pinning a branch, tag, or commit**: pass `-DUIUI_IPR_GIT_TAG=<ref>` (or set `UIUI_IPR_GIT_TAG`) and optionally `-DUIUI_IPR_GIT_REPOSITORY=<url>`.
- **Using an existing local IPR checkout** (for dual-repo development or offline builds): pass `-DUIUI_IPR_SOURCE_DIR=/path/to/IPR` to CMake, or set the `UIUI_IPR_SOURCE_DIR` environment variable / Xcode build setting / `--ipr` flag. Pass `-DUIUI_FETCH_IPR=OFF` (or `--no-fetch` for Web) to disable automatic network fetching.
- **Embedding UiUi in a parent CMake project**: add UiUi with `add_subdirectory` and link `UiUi::UiUi`; if your project already defines an `IPRCore` target, UiUi reuses it without fetching another copy.

### Build options

- `BUILD_TESTING` controls IPR tests; `UIUI_BUILD_TESTS` controls UiUi tests.
- `UIUI_BUILD_SYSTEM_RESOURCES` defaults to `OFF`. When `OFF`, `Image::systemNamed` returns null and icons fall back to text. To bundle your own vector symbol outlines into `UiUi.resources`, pass `-DUIUI_BUILD_SYSTEM_RESOURCES=ON -DUIUI_SYSTEM_SYMBOLS_DIR=<path>` (see [Documentation/SystemSymbols.md](Documentation/SystemSymbols.md) for format and licensing guidance).
- To generate a `compile_commands.json` database for `clangd` on macOS:
  ```sh
  cmake -S . -B .build/macos -DCMAKE_BUILD_TYPE=Debug -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 \
      -DBUILD_TESTING=OFF -DUIUI_BUILD_APPKIT=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  ```

## Architecture and ownership

Public headers live under `include/UiUi/` with matching component directories under `Source/`; each view component keeps its private helpers isolated in its directory.

- **Ownership & threading**: Construct views and controls with `std::make_shared`. Views strongly own their subviews and backing IPR layers with weak parent references. All UI, layout, layer, and event operations run serially on the owning UI thread.
- **Layout**: UiUi uses direct frame-based layout (`layoutSubviews` and `sizeThatFits`) rather than Auto Layout. Bounds changes invalidate layout and request an IPR redraw.
- **Rendering boundary**: UiUi owns views, controls, traits, gestures, and in-process animations, committing each frame's values directly to IPR layers. See [IPR's architecture overview](https://github.com/ktiays/IPR/blob/main/Documentation/Architecture.md) for the rendering pipeline.
- **Colors & traits**: `Color` supports fixed values and dynamic colors resolved against a `TraitCollection` (including light/dark mode and high contrast), propagating automatically from `WindowScene` down through windows, view controllers, and views.
- **Events & gestures**: `WindowScene` manages multi-window hit testing, responder chains, touches, hover, scroll, transform, key events, and gesture recognizer arbitration (failure dependencies, exclusions, delayed delivery, and cancellation). Call `BehaviorSettings::setDesktopInteractionEnabled(true)` to opt into desktop interaction adaptations.
- **Animations**: `uiui::Spring` (`include/UiUi/Animation/Spring.h`, adapted from [Respring](https://github.com/ktiays/Respring)) drives spring animations, `FlexInteraction`, lens motion, and view/controller transitions on each display frame.

```cpp
uiui::Spring spring = uiui::Spring::fromSettlingDuration(0.5, 0.8);
double position = 0;
double velocity = 0;
spring.update(position, velocity, 100, 1.0 / 60.0);
```

## Platform hosts and KitGallery

`KitGallery` is the cross-platform component gallery exercising the full UiUi catalog:

- **macOS & iOS**: Open [`KitGallery/Darwin/KitGallery.xcodeproj`](KitGallery/Darwin/KitGallery.xcodeproj), select **KitGallery** (macOS) or **KitGalleryIOS** (iPhone / iPad), and run (**⌘R**). Or build and launch on macOS with `./script/build_and_run.sh`. See [KitGallery/README.md](KitGallery/README.md).
- **Web (WebGPU & WebGL 2)**: Build, serve, and watch the WebAssembly gallery with `./script/run_web.sh` (or `./script/build_and_run.sh --web`). See [KitGallery/Web/README.md](KitGallery/Web/README.md).
- **Android (Vulkan)**: Build and install the Vulkan-backed Android gallery from `KitGallery/Android/`. See [KitGallery/Android/README.md](KitGallery/Android/README.md).
- **Windows (WebGPU via Dawn)**: Build `KitGalleryWin32` (output `KitGallery.exe`) with CMake and Ninja against a native Windows Dawn package. See [Documentation/Windows.md](Documentation/Windows.md).

## Third-party components

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party license notices (Respring, IPR, `stb_image`, and vector symbol licensing notes).

## License

UiUi is released under the [MIT License](LICENSE).
