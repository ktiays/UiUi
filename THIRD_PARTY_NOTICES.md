# Third-Party Notices

UiUi uses or adapts the following third-party software components and assets.

---

## Respring

- **Location:** `include/UiUi/Animation/Spring.h`, `Source/Animation/Spring.cpp`
- **Upstream:** https://github.com/ktiays/Respring
- **License:** MIT License (`Documentation/Licenses/Respring.txt`)

```text
MIT License

Copyright (c) 2024 ktiays

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

---

## IPR

- **Location:** Fetched automatically into `External/IPR` during build
- **Upstream:** https://github.com/ktiays/IPR
- **License:** MIT License

IPR bundles Clipper2 (Boost Software License 1.0), RTree (Public Domain / MIT), and MaxRects (Public Domain). See IPR's `THIRD_PARTY_NOTICES.md` for full license texts.

---

## stb_image (Web backend)

- **Location:** Used by `Platform/Web/Images/ImageDecoder.cpp` via Emscripten's bundled `stb_image.h`
- **Upstream:** https://github.com/nothings/stb
- **Author:** Sean Barrett
- **License:** Dual-licensed under MIT License or Public Domain (Unlicense)

---

## Apple SF Symbols (optional macOS build-time collection)

UiUi does not commit or distribute Apple SF Symbols artwork. When `UIUI_BUILD_SYSTEM_RESOURCES=ON` on macOS, `script/resources/SymbolImporter` extracts symbol outlines locally from the host macOS system fonts into the build directory (`UiUi.resources`). Apple's SF Symbols are subject to Apple's license terms (including restrictions against redistribution and use outside Apple platforms). Pass `-DUIUI_BUILD_SYSTEM_RESOURCES=OFF` to omit `UiUi.resources` and fall back to text labels.
