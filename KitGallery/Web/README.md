# KitGallery for the web

The UiUi component gallery compiled to WebAssembly with Emscripten and rendered by IPR's WebGPU or WebGL 2 backend into a canvas. Each backend compiles into its own `.js` and `.wasm` artifact (`KitGalleryWebGPU` and `KitGalleryWebGL`), and `KitGalleryWeb.html` probes WebGPU availability at startup to load WebGPU when available or fall back to WebGL 2 otherwise (`?backend=webgpu`, `?backend=webgl`, or `?backend=webgl2` overrides selection).

## Build and run

On first run, `script/web/build.py` automatically fetches IPR into `External/IPR` (pass `--ipr /path/to/IPR` or set `UIUI_IPR_SOURCE_DIR` to use an existing local checkout). Build, serve, and watch for source changes from the UiUi root:

```sh
./script/run_web.sh                   # Release (.build/Web, WebGPU + WebGL 2), serves and watches
./script/run_web.sh --backend webgl   # Release, WebGL 2 only
./script/run_web.sh --debug           # Debug (IPR_DEBUG diagnostics, -O0), into .build/Web-Debug
```

`./script/build_and_run.sh --web` forwards to `./script/run_web.sh`. For a single build without watching, call `script/web/build.py` directly:

```sh
python3 script/web/build.py --serve                   # Release, both backends, into .build/Web
python3 script/web/build.py --backend webgl --serve   # Release, WebGL 2 only
python3 script/web/build.py --debug --serve           # Debug (IPR_DEBUG diagnostics, -O0), into .build/Web-Debug
```

The server listens on `0.0.0.0:8780`. Open <http://127.0.0.1:8780/> (or `/KitGalleryWeb.html`) locally; append `?backend=webgl` to force WebGL 2 or `?backend=webgpu` to force WebGPU. WebGPU needs a secure context (`localhost` or HTTPS) in a WebGPU-capable browser; WebGL 2 works across browsers and `WKWebView` (including non-secure HTTP contexts).

Options: `--backend {both,webgpu,webgl}` (default `both`), `--port`, `--no-watch`, `--serve-only`, `--reconfigure`, `--no-fetch`, `--ipr`, and `--dist <dir>` (stages clean static files `index.html`, `.js`, and `.wasm`). With `--watch`, saving a UiUi or IPR source file rebuilds incrementally and reloads open browser tabs.

The build fetches IPR into `External/IPR` and uses Emscripten and Dawn's `emdawnwebgpu` port inside IPR's `External/` directory (running IPR's `Scripts/fetch-emsdk.py` and `Scripts/fetch-dawn.py` automatically when missing). The SDK environment is scoped strictly to the build subprocesses.

## The page

- **Window & layout**: The canvas fills the viewport. At 700 points wide or above, the gallery presents the pad sidebar layout (`SplitViewController` with `CollectionLayoutListAppearance::Sidebar`); narrower viewports collapse to the phone `InsetGrouped` navigation stack in place.
- **Safe area**: Reserves 32 points at the top and 20 points at the bottom (plus CSS `env(safe-area-inset-*)` on edge-to-edge mobile displays) and draws `HomeGrabberView` at the bottom edge.
- **Query options**: `?appearance=light` / `?appearance=dark` overrides browser appearance; `?component=<name>` opens a component page directly; `?wheelLog` logs raw wheel events to the console.
- **Pointer**: Mouse press, drag, wheel/trackpad scroll, Escape cancellation, and multi-touch contacts are supported. Enabling **Show Custom Pointer** on the Pointer page demonstrates UiUi's drawn pointer and pointer-lock requests.

## How it is built

- `cmake/Web.cmake` builds `UiUiWeb` (the browser host) and `KitGalleryWeb`. Referenced system symbols and optional gallery resources are embedded directly into static storage (`-sFILESYSTEM=0`). Non-Debug builds enable LTO, hidden visibility, Closure Compiler minification (`Platform/Web/closure-externs.js`), Wasm symbol stripping (`--strip-all`), and shader minification.
- `Platform/Web/UiUiCanvasHost` manages the WebGPU/WebGL 2 device, canvas sizing at `devicePixelRatio`, an idle-pausing `requestAnimationFrame` loop (`Platform/Web/Internal/AnimationFrameLoop.h`), and Pointer/Wheel/Key event translation.
- Platform services in the browser:
  - **Text** (`Typeset/Platform/Web`): 2D canvas measurement/rendering with system UI fonts and `Intl.Segmenter` word/grapheme breaking.
  - **Vector symbols** (`Platform/Web/Images/PathRasterizer.cpp`): 2D canvas path rasterization.
  - **Image decoding** (`Platform/Web/Images/ImageDecoder.cpp`): `stb_image` bundled with Emscripten.

## Known limitations

- **External filters**: External custom filters are not supported on IPR's WebGPU/WebGL 2 backends (see IPR's [Backends guide](https://github.com/ktiays/IPR/blob/main/Documentation/Backends.md)).
- **Text**: Multi-run mixed-direction lines lay out runs in logical order, justified text is left-aligned, and browser font metrics can differ slightly from Core Text.
- **Images**: `stb_image` ignores embedded color profiles and gamma.
- **Platform features**: Haptics, IME/text input, accessibility, and system status bar contents are not provided in the browser host.
