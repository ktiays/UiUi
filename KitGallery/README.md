# KitGallery

Native platform applications for previewing and exercising UiUi components.

- `Darwin/KitGallery.xcodeproj`: AppKit application for macOS (`KitGallery`) and UIKit application for iOS (`KitGalleryIOS`).
- `Web`: the gallery running in a browser over IPR's WebGPU or WebGL 2 backend. Build, serve, and watch it with `./script/run_web.sh` or `./script/build_and_run.sh --web` ([Web/README.md](Web/README.md)).
- `Android`: the gallery on Android 8.0 or later, rendered by IPR's Vulkan backend ([Android/README.md](Android/README.md)).

## macOS gallery

Open `Darwin/KitGallery.xcodeproj`, select the **KitGallery** scheme and **My Mac**, and run (⌘R). Select a component in the sidebar and use **Reset Preview** to recreate its state.

The gallery covers **Picker View**, **Context Menu**, **Slider**, **Visual Effect** (`BlurEffect`, `VibrancyEffect`, `GlassEffect`, `GlassContainerEffect`), **Progress View**, **Activity Indicator**, **Stepper**, **Page Control**, **Tab Bar**, **Segmented Control**, **Switch**, **Liquid Lens**, **Control & Flex**, **Image View**, **View**, **Button**, **Text**, **Scroll View**, **Navigation**, **Collection View**, **Alert**, and **Pointer**. The entire content area is one UiUi view hierarchy; AppKit supplies only the window, system menu, and full-window `UiUiHostView`.

`./script/build_and_run.sh` builds and launches the macOS app in Release (set `UIUI_BUILD_TYPE=Debug` for Debug). Optional modes include `--web`, `--verify`, `--debug`, `--logs`, and `--telemetry`.

## iOS gallery

Select **KitGalleryIOS** and an iPhone or iPad destination, then run. The interface is a UiUi `SplitViewController` whose primary column is a `NavigationController` rooted at `GalleryListViewController`:

- Expanded on iPad or wide browser viewports, the catalog uses `CollectionLayoutListAppearance::Sidebar` across five categorized sections (`Controls`, `Materials & Effects`, `Bars & Presentation`, `Content & Indicators`, and `Layout & Containers`) with persistent selection.
- Collapsed on iPhone, it switches to `InsetGrouped` with disclosure accessories, pushing pages on selection and popping via the back button or leading-edge swipe.

Launch with `-component "<name>"` (for example `-component Navigation`) to open a component page directly, or `-component Alert -alert "Two Actions"` to present an alert sample on launch.

`Platform/UIKit/UiUiHostView` connects `WindowScene` to `CAMetalLayer`, converts touch, Pencil, and pointer input into UiUi events, forwards safe area insets and traits, advances updates with `CADisplayLink`, and cancels input when the scene deactivates.

## Building dependencies

Install CMake and Xcode's Metal Toolchain. On first build, Xcode's dependency build phase automatically fetches IPR into `External/IPR` (set the `UIUI_IPR_SOURCE_DIR` build setting or environment variable to use an existing local IPR checkout instead). The script compiles the CMake static libraries and `default.metallib` into Xcode's intermediates directory incrementally.
