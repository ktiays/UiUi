# Building and running UiUi on Windows

UiUi runs on Windows 10 and 11 (x64) as a native Win32 application. IPR presents frames through its WebGPU backend on Dawn (D3D12), Typeset shapes and rasterizes text with DirectWrite and Direct2D, and the Win32 host in `Platform/Windows/` turns the window's messages into UiUi input.

![KitGallery running on Windows](Images/Windows/kitgallery.png)

## Requirements

- Visual Studio 2022 Build Tools (MSVC 14.44 or newer), the Windows 10/11 SDK, CMake 3.20+, Ninja and Python 3.
- A native Windows Dawn package (`webgpu.h`, its CMake config and `webgpu_dawn.lib`). Pass its config directory as `-DDawn_DIR=<dawn>/lib/cmake/Dawn`. Dawn releases from late 2026 are built with MSVC 14.5x and reference STL helpers that the Visual Studio 2022 toolset does not ship; an earlier 2026 `windows-latest-Release` package such as v20260130.200839 links with MSVC 14.44.
- At run time Dawn loads `dxil.dll`, `dxcompiler.dll` and `d3dcompiler_47.dll` from the executable's directory. `cmake/Windows.cmake` copies them from the Windows SDK's `bin/<version>/x64` directory after each link; set `-DUIUI_WIN32_DAWN_RUNTIME_DIR=<dir>` to take them from elsewhere.

## Building

```sh
cmake -S UiUi -B .build/Windows -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DUIUI_IPR_SOURCE_DIR=../IPR -DIPR_WEBGPU=ON -DDawn_DIR=<dawn>/lib/cmake/Dawn
cmake --build .build/Windows --target KitGalleryWin32
```

`UIUI_BUILD_WIN32` is on by default on Windows and adds these targets:

| Target | Output | Notes |
| --- | --- | --- |
| `UiUiWin32` | `UiUiWin32.lib` | The host library (`UiUi::Win32`). |
| `KitGalleryWin32` | `KitGallery.exe` | The component gallery, on by default (`UIUI_BUILD_WIN32_GALLERY`). |
| `UiUiWin32Smoke` | `UiUiWin32Smoke.exe` | A small example window, off by default (`UIUI_BUILD_WIN32_SMOKE`). |

## Components

- **Platform services** (`Platform/Windows/`): `ResourceLocation` resolves resource archives beside the executable or compiled into static storage; `DefaultWritingDirection` reads the user's locale reading layout; `ImageDecoder` decodes PNG and JPEG data with the vendored `stb_image` 2.34; `PathRasterizer` fills vector glyphs in software with 4x4 supersampling, like the Android build's fallback.
- **Typeset** (`Typeset/Platform/Windows/`): fonts come from DirectWrite's system collection (`Segoe UI` is the system UI face); `WinText` measures runs with a bounded short-string cache, takes grapheme clusters from the shaper's cluster metrics and line-break opportunities from `IDWriteTextAnalyzer`, and rasterizes regions into premultiplied BGRA8 with an `ID2D1DCRenderTarget`. Line breaking, truncation and stacking reuse the shared Typeset layout rules.
- **Host** (`Platform/Windows/include/UiUiWin32Host.h`): a Win32 window with per-monitor DPI awareness, a `tick`/`run` loop driven by the window's message queue, presentation through `ipr::webgpu::SurfaceOutput` on a Windows HWND surface, mouse, hover, wheel and key translation (reusing `detail::WheelEventInterpreter`), and `post` for tasks queued from other threads.
- **KitGallery** (`KitGallery/Windows/`): `KitGallery.exe` opens the shared gallery split view; its image contents are painted with a software `GalleryCanvas`.

## Tests

```sh
ctest --test-dir .build/Windows --output-on-failure
```

The native UiUi and Typeset suites run on Windows; `TypesetTests` covers line composition, composed characters and emoji sequences, truncation, and bit-exact region rasterization. The IPR native and WebGPU suites run from IPR's own CMake build with `-DIPR_WEBGPU=ON`.

## Known limitations

- `TextAttributes::kern` is added when measuring but is not applied when drawing on Windows.
- `Font::named` looks up installed family names, not PostScript names.
- Emoji fall back to monochrome outline glyphs through Direct2D.
- There is no text input inside the UiUi canvas yet; a host that needs text entry has to provide a native control.
