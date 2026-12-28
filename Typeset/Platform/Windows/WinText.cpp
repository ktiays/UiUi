//
//  WinText.cpp
//  DirectWrite + Direct2D implementation of Typeset's Windows text engine.
//

#include "Typeset/Platform/Windows/WinText.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace typeset::detail::wintext {
namespace {

std::wstring toWide(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) {
        return {};
    }
    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length);
    return result;
}

struct FontEntry {
    std::string family;
    int weight = 400;
    bool italic = false;
    double pointSize = 17;
    ComPtr<IDWriteTextFormat> format;
    FontMetrics metrics;
};

struct Engine {
    ComPtr<IDWriteFactory> dwrite;
    ComPtr<ID2D1Factory> d2d;
    ComPtr<IDWriteFontCollection> fonts;
    ComPtr<IDWriteTextFormat> defaultFormat;
    std::vector<FontEntry> entries;
    std::unordered_map<std::string, int> fontKeys;

    Engine() {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, d2d.GetAddressOf()))) {
            throw std::runtime_error("Direct2D factory creation failed");
        }
        if (FAILED(DWriteCreateFactory(
                DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown **>(dwrite.GetAddressOf())
            ))) {
            throw std::runtime_error("DirectWrite factory creation failed");
        }
        if (FAILED(dwrite->GetSystemFontCollection(&fonts, FALSE))) {
            throw std::runtime_error("DirectWrite system font collection unavailable");
        }
        const HRESULT hr = dwrite->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_REGULAR, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            17.0f, L"en-us", &defaultFormat
        );
        if (FAILED(hr)) {
            throw std::runtime_error("DirectWrite default text format creation failed");
        }
        defaultFormat->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
};

Engine &engine() {
    static Engine instance;
    return instance;
}

int addFont(std::string_view family, int weight, bool italic, double pointSize, bool allowFallback) {
    Engine &e = engine();
    std::string key(family);
    char numbers[96];
    std::snprintf(
        numbers, sizeof(numbers), "|%d|%d|%llu", weight, italic ? 1 : 0,
        static_cast<unsigned long long>(std::bit_cast<uint64_t>(pointSize == 0.0 ? 0.0 : pointSize))
    );
    key += numbers;
    if (const auto found = e.fontKeys.find(key); found != e.fontKeys.end()) {
        return found->second;
    }

    FontEntry entry;
    entry.family = std::string(family);
    entry.weight = weight;
    entry.italic = italic;
    entry.pointSize = pointSize;
    std::wstring wideFamily = toWide(family);
    if (wideFamily.empty()) {
        wideFamily = L"Segoe UI";
    }
    const DWRITE_FONT_WEIGHT dwriteWeight =
        static_cast<DWRITE_FONT_WEIGHT>(std::clamp(weight, 1, 999));
    const DWRITE_FONT_STYLE style = italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL;
    HRESULT hr = e.dwrite->CreateTextFormat(
        wideFamily.c_str(), nullptr, dwriteWeight, style, DWRITE_FONT_STRETCH_NORMAL,
        static_cast<float>(pointSize), L"en-us", &entry.format
    );
    if (FAILED(hr) && allowFallback) {
        hr = e.dwrite->CreateTextFormat(
            L"Segoe UI", nullptr, dwriteWeight, style, DWRITE_FONT_STRETCH_NORMAL,
            static_cast<float>(pointSize), L"en-us", &entry.format
        );
    }
    if (SUCCEEDED(hr) && entry.format) {
        entry.format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        ComPtr<IDWriteFontFamily> fontFamily;
        UINT32 familyIndex = 0;
        BOOL exists = FALSE;
        if (SUCCEEDED(e.fonts->FindFamilyName(wideFamily.c_str(), &familyIndex, &exists)) && exists) {
            e.fonts->GetFontFamily(familyIndex, &fontFamily);
        } else if (SUCCEEDED(e.fonts->FindFamilyName(L"Segoe UI", &familyIndex, &exists)) && exists) {
            e.fonts->GetFontFamily(familyIndex, &fontFamily);
        }
        if (fontFamily) {
            ComPtr<IDWriteFont> font;
            if (SUCCEEDED(fontFamily->GetFirstMatchingFont(
                    dwriteWeight, DWRITE_FONT_STRETCH_NORMAL, style, &font
                )) &&
                font) {
                DWRITE_FONT_METRICS metrics{};
                font->GetMetrics(&metrics);
                const double scale = metrics.designUnitsPerEm > 0
                                         ? pointSize / static_cast<double>(metrics.designUnitsPerEm)
                                         : pointSize / 2048.0;
                entry.metrics.ascent = static_cast<double>(metrics.ascent) * scale;
                entry.metrics.descent = static_cast<double>(metrics.descent) * scale;
                entry.metrics.capHeight = static_cast<double>(metrics.capHeight) * scale;
                entry.metrics.xHeight = static_cast<double>(metrics.xHeight) * scale;
            }
        }
    }

    const int index = static_cast<int>(e.entries.size());
    e.entries.push_back(std::move(entry));
    e.fontKeys.emplace(std::move(key), index);
    return index;
}

// Measure cache for short strings: laying out and shaping the same label text happens repeatedly
// during line breaking and hit queries.
struct MeasureKey {
    int font = 0;
    uint64_t kernBits = 0;
    std::u16string text;

    bool operator==(const MeasureKey &) const = default;
};

struct MeasureKeyHash {
    size_t operator()(const MeasureKey &key) const noexcept {
        uint64_t hash = 14695981039346656037ULL;
        const auto mix = [&](uint64_t value) {
            hash ^= value;
            hash *= 1099511628211ULL;
        };
        mix(static_cast<uint64_t>(key.font));
        mix(key.kernBits);
        for (const char16_t unit : key.text) {
            mix(unit);
        }
        return static_cast<size_t>(hash);
    }
};

constexpr size_t kMaximumCachedTextLength = 128;
constexpr size_t kMeasureCacheLimit = 8192;

// The COM pieces for IDWriteTextAnalyzer script and line-break analysis.
class AnalysisSource final : public IDWriteTextAnalysisSource {
    public:
    AnalysisSource(const WCHAR *text, UINT32 length) : text_(text), length_(length) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **object) override {
        if (!object) {
            return E_INVALIDARG;
        }
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteTextAnalysisSource)) {
            *object = static_cast<IDWriteTextAnalysisSource *>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++references_;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG value = --references_;
        if (value == 0) {
            delete this;
        }
        return value;
    }

    HRESULT STDMETHODCALLTYPE GetTextAtPosition(UINT32 position, WCHAR const **textString, UINT32 *textLength)
        override {
        if (!textString || !textLength) {
            return E_INVALIDARG;
        }
        if (position >= length_) {
            *textString = nullptr;
            *textLength = 0;
            return S_OK;
        }
        *textString = text_ + position;
        *textLength = length_ - position;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetTextBeforePosition(UINT32 position, WCHAR const **textString, UINT32 *textLength)
        override {
        if (!textString || !textLength) {
            return E_INVALIDARG;
        }
        if (position == 0 || position > length_) {
            *textString = nullptr;
            *textLength = 0;
            return S_OK;
        }
        *textString = text_;
        *textLength = position;
        return S_OK;
    }
    DWRITE_READING_DIRECTION STDMETHODCALLTYPE GetParagraphReadingDirection() override {
        return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT;
    }
    HRESULT STDMETHODCALLTYPE GetLocaleName(UINT32 position, UINT32 *textLength, WCHAR const **localeName)
        override {
        if (!textLength || !localeName) {
            return E_INVALIDARG;
        }
        if (position >= length_) {
            *textLength = 0;
            *localeName = nullptr;
            return S_OK;
        }
        *textLength = length_ - position;
        *localeName = L"en-us";
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetNumberSubstitution(
        UINT32 position, UINT32 *textLength, IDWriteNumberSubstitution **numberSubstitution
    ) override {
        if (!textLength || !numberSubstitution) {
            return E_INVALIDARG;
        }
        *textLength = position >= length_ ? 0 : length_ - position;
        *numberSubstitution = nullptr;
        return S_OK;
    }

    private:
    std::atomic<ULONG> references_{1};
    const WCHAR *text_;
    UINT32 length_;
};

class AnalysisSink final : public IDWriteTextAnalysisSink {
    public:
    struct ScriptRun {
        UINT32 position = 0;
        UINT32 length = 0;
    };
    std::vector<ScriptRun> scriptRuns;
    std::vector<DWRITE_LINE_BREAKPOINT> breakpoints;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **object) override {
        if (!object) {
            return E_INVALIDARG;
        }
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteTextAnalysisSink)) {
            *object = static_cast<IDWriteTextAnalysisSink *>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++references_;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG value = --references_;
        if (value == 0) {
            delete this;
        }
        return value;
    }

    HRESULT STDMETHODCALLTYPE SetScriptAnalysis(
        UINT32 position, UINT32 length, DWRITE_SCRIPT_ANALYSIS const *
    ) override {
        scriptRuns.push_back({position, length});
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetLineBreakpoints(
        UINT32 position, UINT32 length, DWRITE_LINE_BREAKPOINT const *lineBreakpoints
    ) override {
        if (lineBreakpoints && position <= breakpoints.size() &&
            length <= breakpoints.size() - position) {
            std::memcpy(breakpoints.data() + position, lineBreakpoints, length * sizeof(DWRITE_LINE_BREAKPOINT));
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetBidiLevel(UINT32, UINT32, UINT8, UINT8) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetNumberSubstitution(UINT32, UINT32, IDWriteNumberSubstitution *) override {
        return S_OK;
    }

    private:
    std::atomic<ULONG> references_{1};
};

// The drawing surface: a top-down 32-bit DIB section and a Direct2D DC render target bound to it.
struct DrawState {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    void *bits = nullptr;
    size_t width = 0;
    size_t height = 0;
    ComPtr<ID2D1DCRenderTarget> target;
    bool active = false;

    ~DrawState() {
        releaseBitmap();
        if (dc) {
            DeleteDC(dc);
        }
    }

    void releaseBitmap() {
        if (dc && previous) {
            SelectObject(dc, previous);
            previous = nullptr;
        }
        if (bitmap) {
            DeleteObject(bitmap);
            bitmap = nullptr;
        }
        bits = nullptr;
        width = 0;
        height = 0;
    }

    bool ensureTarget(ID2D1Factory *factory) {
        if (target) {
            return true;
        }
        const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f,
            D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT
        );
        return SUCCEEDED(factory->CreateDCRenderTarget(&properties, &target));
    }

    bool ensureBitmap(size_t newWidth, size_t newHeight) {
        if (bitmap && width == newWidth && height == newHeight) {
            return true;
        }
        releaseBitmap();
        if (!dc) {
            dc = CreateCompatibleDC(nullptr);
            if (!dc) {
                return false;
            }
        }
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = static_cast<LONG>(newWidth);
        info.bmiHeader.biHeight = -static_cast<LONG>(newHeight);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void *pixels = nullptr;
        HBITMAP created = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!created || !pixels) {
            if (created) {
                DeleteObject(created);
            }
            return false;
        }
        previous = SelectObject(dc, created);
        bitmap = created;
        bits = pixels;
        width = newWidth;
        height = newHeight;
        return true;
    }
};

DrawState &drawState() {
    static DrawState state;
    return state;
}

float clampChannel(double value) {
    if (!std::isfinite(value)) {
        return 0.0f;
    }
    return static_cast<float>(std::min(1.0, std::max(0.0, value)));
}

} // namespace

int fontIndex(const std::string &family, int weight, bool italic, double pointSize) {
    return addFont(family, weight, italic, pointSize, true);
}

bool findFamily(const std::string &family) {
    Engine &e = engine();
    const std::wstring wide = toWide(family);
    if (wide.empty()) {
        return false;
    }
    UINT32 index = 0;
    BOOL exists = FALSE;
    if (FAILED(e.fonts->FindFamilyName(wide.c_str(), &index, &exists))) {
        return false;
    }
    return exists == TRUE;
}

FontMetrics fontMetrics(int font) {
    const Engine &e = engine();
    if (font < 0 || static_cast<size_t>(font) >= e.entries.size()) {
        return {};
    }
    return e.entries[static_cast<size_t>(font)].metrics;
}

double measure(int font, const char16_t *text, size_t length, double kern) {
    if (length == 0 || !text) {
        return 0.0;
    }
    Engine &e = engine();
    if (font < 0 || static_cast<size_t>(font) >= e.entries.size()) {
        return 0.0;
    }
    const uint64_t kernBits = std::bit_cast<uint64_t>(kern == 0.0 ? 0.0 : kern);
    const bool cacheable = length <= kMaximumCachedTextLength;
    MeasureKey key;
    if (cacheable) {
        key.font = font;
        key.kernBits = kernBits;
        key.text.assign(text, length);
        static std::mutex cacheMutex;
        static std::unordered_map<MeasureKey, double, MeasureKeyHash> cache;
        {
            std::lock_guard lock(cacheMutex);
            if (const auto found = cache.find(key); found != cache.end()) {
                return found->second;
            }
        }
        ComPtr<IDWriteTextLayout> layout;
        double width = 0.0;
        if (SUCCEEDED(e.dwrite->CreateTextLayout(
                reinterpret_cast<const WCHAR *>(text), static_cast<UINT32>(length),
                e.entries[static_cast<size_t>(font)].format.Get(), 1.0e7f, 1.0e7f, &layout
            )) &&
            layout) {
            layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            DWRITE_TEXT_METRICS metrics{};
            if (SUCCEEDED(layout->GetMetrics(&metrics))) {
                width = static_cast<double>(metrics.widthIncludingTrailingWhitespace);
            }
        }
        width += kern * static_cast<double>(length);
        {
            std::lock_guard lock(cacheMutex);
            if (cache.size() >= kMeasureCacheLimit) {
                cache.clear();
            }
            cache.emplace(std::move(key), width);
        }
        return width;
    }
    ComPtr<IDWriteTextLayout> layout;
    double width = 0.0;
    if (SUCCEEDED(e.dwrite->CreateTextLayout(
            reinterpret_cast<const WCHAR *>(text), static_cast<UINT32>(length),
            e.entries[static_cast<size_t>(font)].format.Get(), 1.0e7f, 1.0e7f, &layout
        )) &&
        layout) {
        layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        DWRITE_TEXT_METRICS metrics{};
        if (SUCCEEDED(layout->GetMetrics(&metrics))) {
            width = static_cast<double>(metrics.widthIncludingTrailingWhitespace);
        }
    }
    return width + kern * static_cast<double>(length);
}

std::vector<uint8_t> segment(const char16_t *text, size_t length) {
    std::vector<uint8_t> flags(length + 1, 0);
    flags[0] |= GraphemeBoundary;
    flags[length] |= GraphemeBoundary;
    if (length == 0 || !text) {
        return flags;
    }
    Engine &e = engine();
    const auto *wide = reinterpret_cast<const WCHAR *>(text);
    const UINT32 count = static_cast<UINT32>(length);

    // Grapheme clusters from the shaper's cluster metrics of the whole text.
    ComPtr<IDWriteTextLayout> layout;
    if (SUCCEEDED(e.dwrite->CreateTextLayout(
            wide, count, e.defaultFormat.Get(), 1.0e7f, 1.0e7f, &layout
        )) &&
        layout) {
        layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        UINT32 clusterCount = 0;
        layout->GetClusterMetrics(nullptr, 0, &clusterCount);
        if (clusterCount > 0) {
            std::vector<DWRITE_CLUSTER_METRICS> clusters(clusterCount);
            if (SUCCEEDED(layout->GetClusterMetrics(clusters.data(), clusterCount, &clusterCount))) {
                // Clusters are listed in logical order; their start positions are the cumulative lengths.
                size_t position = 0;
                for (UINT32 index = 0; index < clusterCount; ++index) {
                    if (position < length) {
                        flags[position] |= GraphemeBoundary;
                    }
                    position += clusters[index].length;
                }
            }
        }
    }

    // Line-break opportunities from IDWriteTextAnalyzer per script run.
    ComPtr<IDWriteTextAnalyzer> analyzer;
    if (SUCCEEDED(e.dwrite->CreateTextAnalyzer(&analyzer)) && analyzer) {
        ComPtr<AnalysisSource> source(new AnalysisSource(wide, count));
        ComPtr<AnalysisSink> scriptSink(new AnalysisSink());
        if (SUCCEEDED(analyzer->AnalyzeScript(source.Get(), 0, count, scriptSink.Get()))) {
            ComPtr<AnalysisSink> breakSink(new AnalysisSink());
            breakSink->breakpoints.assign(length, DWRITE_LINE_BREAKPOINT{});
            for (const auto &run : scriptSink->scriptRuns) {
                analyzer->AnalyzeLineBreakpoints(source.Get(), run.position, run.length, breakSink.Get());
            }
            const auto &breakpoints = breakSink->breakpoints;
            for (size_t index = 1; index < length; ++index) {
                const auto after = breakpoints[index - 1].breakConditionAfter;
                const auto before = breakpoints[index].breakConditionBefore;
                bool allowed = false;
                if (after == DWRITE_BREAK_CONDITION_MUST_BREAK || before == DWRITE_BREAK_CONDITION_MUST_BREAK) {
                    allowed = true;
                } else if (after == DWRITE_BREAK_CONDITION_MAY_NOT_BREAK ||
                           before == DWRITE_BREAK_CONDITION_MAY_NOT_BREAK) {
                    allowed = false;
                } else if (after == DWRITE_BREAK_CONDITION_CAN_BREAK ||
                           before == DWRITE_BREAK_CONDITION_CAN_BREAK) {
                    allowed = true;
                }
                if (allowed) {
                    flags[index] |= LineBreakOpportunity;
                }
            }
        }
    }
    return flags;
}

void beginDrawing(
    size_t width,
    size_t height,
    double scale,
    double originX,
    double originY,
    double clipWidth,
    double clipHeight
) {
    DrawState &state = drawState();
    if (state.active) {
        state.target->PopAxisAlignedClip();
        state.target->EndDraw();
        state.active = false;
    }
    if (width == 0 || height == 0 || width > 16384 || height > 16384 || !(scale > 0.0) ||
        !std::isfinite(scale) || !std::isfinite(originX) || !std::isfinite(originY)) {
        return;
    }
    if (!state.ensureTarget(engine().d2d.Get()) || !state.ensureBitmap(width, height)) {
        return;
    }
    RECT rect{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    if (FAILED(state.target->BindDC(state.dc, &rect))) {
        return;
    }
    state.target->BeginDraw();
    state.target->Clear(D2D1_COLOR_F{0.0f, 0.0f, 0.0f, 0.0f});
    const auto transform =
        D2D1::Matrix3x2F::Scale(static_cast<float>(scale), static_cast<float>(scale)) *
        D2D1::Matrix3x2F::Translation(static_cast<float>(-originX), static_cast<float>(-originY));
    state.target->SetTransform(transform);
    state.target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    state.target->PushAxisAlignedClip(
        D2D1::RectF(0.0f, 0.0f, static_cast<float>(clipWidth), static_cast<float>(clipHeight)),
        D2D1_ANTIALIAS_MODE_ALIASED
    );
    state.active = true;
}

void drawText(
    int font,
    const char16_t *text,
    size_t length,
    double kern,
    double x,
    double y,
    Color color,
    bool rightToLeft
) {
    (void)kern;
    (void)rightToLeft;
    DrawState &state = drawState();
    if (!state.active || length == 0 || !text || !state.target) {
        return;
    }
    Engine &e = engine();
    if (font < 0 || static_cast<size_t>(font) >= e.entries.size()) {
        return;
    }
    const float red = clampChannel(color.red);
    const float green = clampChannel(color.green);
    const float blue = clampChannel(color.blue);
    const float alpha = clampChannel(color.alpha);
    if (alpha <= 0.0f) {
        return;
    }
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(e.dwrite->CreateTextLayout(
            reinterpret_cast<const WCHAR *>(text), static_cast<UINT32>(length),
            e.entries[static_cast<size_t>(font)].format.Get(), 1.0e7f, 1.0e7f, &layout
        )) ||
        !layout) {
        return;
    }
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    DWRITE_LINE_METRICS lineMetrics{};
    UINT32 lineCount = 0;
    if (FAILED(layout->GetLineMetrics(&lineMetrics, 1, &lineCount)) || lineCount == 0) {
        return;
    }
    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(state.target->CreateSolidColorBrush(D2D1_COLOR_F{red, green, blue, alpha}, &brush)) || !brush) {
        return;
    }
    state.target->DrawTextLayout(
        D2D1::Point2F(static_cast<float>(x), static_cast<float>(y - static_cast<double>(lineMetrics.baseline))),
        layout.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE
    );
}

std::vector<uint8_t> finishDrawing(size_t width, size_t height) {
    DrawState &state = drawState();
    std::vector<uint8_t> pixels(width * height * 4, 0);
    if (!state.active) {
        return pixels;
    }
    state.target->PopAxisAlignedClip();
    state.target->EndDraw();
    state.active = false;
    if (state.bits && state.width == width && state.height == height) {
        std::memcpy(pixels.data(), state.bits, pixels.size());
    }
    return pixels;
}

bool isRightToLeft(char32_t character) {
    return (character >= 0x0590 && character <= 0x08FF) || (character >= 0xFB1D && character <= 0xFDFF) ||
           (character >= 0xFE70 && character <= 0xFEFF) || (character >= 0x10800 && character <= 0x10FFF) ||
           (character >= 0x1E800 && character <= 0x1EFFF);
}

bool isLeftToRight(char32_t character) {
    if ((character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z')) {
        return true;
    }
    // Letters of the other scripts, short of the punctuation, symbol and emoji blocks.
    return character >= 0x00C0 && !isRightToLeft(character) &&
           !(character >= 0x2000 && character <= 0x2BFF) && !(character >= 0x3000 && character <= 0x303F) &&
           !(character >= 0xFE00 && character <= 0xFE0F) && !(character >= 0x1F000 && character <= 0x1FFFF);
}

} // namespace typeset::detail::wintext
