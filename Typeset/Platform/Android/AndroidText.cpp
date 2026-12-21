//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Typeset/Platform/Android/AndroidText.h"
#include <android/bitmap.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <tuple>
#include <unordered_map>

namespace typeset {

namespace {

struct BridgeState {
    std::mutex mutex;
    JavaVM *vm = nullptr;
    jclass graphicsClass = nullptr;
    jmethodID registerFontMethod = nullptr;
    jmethodID hasNamedFontMethod = nullptr;
    jmethodID fontMetricsMethod = nullptr;
    jmethodID measureTextMethod = nullptr;
    jmethodID segmentTextMethod = nullptr;
    jmethodID beginTextDrawingMethod = nullptr;
    jmethodID drawTextMethod = nullptr;
    jmethodID finishTextDrawingMethod = nullptr;
};

BridgeState &bridgeState() {
    static BridgeState state;
    return state;
}

JNIEnv *currentEnv() {
    BridgeState &state = bridgeState();
    JavaVM *vm = nullptr;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        vm = state.vm;
    }
    if (!vm) {
        return nullptr;
    }
    JNIEnv *env = nullptr;
    const jint status = vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6);
    if (status == JNI_OK) {
        return env;
    }
    if (status == JNI_EDETACHED) {
        if (vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
            return env;
        }
    }
    return nullptr;
}

void clearExceptionIfNeeded(JNIEnv *env) {
    if (env && env->ExceptionCheck()) {
        env->ExceptionClear();
    }
}

int packColorARGB(Color color) {
    const auto channel = [](double value) -> uint32_t {
        return static_cast<uint32_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
    };
    const uint32_t a = channel(color.alpha);
    const uint32_t r = channel(color.red);
    const uint32_t g = channel(color.green);
    const uint32_t b = channel(color.blue);
    return static_cast<int>((a << 24) | (r << 16) | (g << 8) | b);
}

struct FontKey {
    std::string family;
    double pointSize = 0;
    int weight = 400;
    bool italic = false;

    bool operator==(const FontKey &other) const {
        return family == other.family && pointSize == other.pointSize && weight == other.weight &&
               italic == other.italic;
    }
};

struct FontKeyHash {
    size_t operator()(const FontKey &key) const noexcept {
        size_t hash = std::hash<std::string>{}(key.family);
        hash = hash * 31 + std::hash<double>{}(key.pointSize);
        hash = hash * 31 + static_cast<size_t>(key.weight);
        hash = hash * 31 + static_cast<size_t>(key.italic);
        return hash;
    }
};

} // namespace

namespace android {

void setJavaBridge(JavaVM *vm, jclass graphicsClass) {
    BridgeState &state = bridgeState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.vm = vm;
    if (!vm || !graphicsClass) {
        return;
    }
    JNIEnv *env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK || !env) {
        return;
    }
    if (state.graphicsClass) {
        env->DeleteGlobalRef(state.graphicsClass);
    }
    state.graphicsClass = static_cast<jclass>(env->NewGlobalRef(graphicsClass));
    state.registerFontMethod =
        env->GetStaticMethodID(state.graphicsClass, "registerFont", "(Ljava/lang/String;DIZ)I");
    state.hasNamedFontMethod =
        env->GetStaticMethodID(state.graphicsClass, "hasNamedFont", "(Ljava/lang/String;)Z");
    state.fontMetricsMethod = env->GetStaticMethodID(state.graphicsClass, "fontMetrics", "(I[D)V");
    state.measureTextMethod =
        env->GetStaticMethodID(state.graphicsClass, "measureText", "(ILjava/lang/String;D)D");
    state.segmentTextMethod =
        env->GetStaticMethodID(state.graphicsClass, "segmentText", "(Ljava/lang/String;[B)V");
    state.beginTextDrawingMethod =
        env->GetStaticMethodID(state.graphicsClass, "beginTextDrawing", "(IIDDDDD)V");
    state.drawTextMethod =
        env->GetStaticMethodID(state.graphicsClass, "drawText", "(ILjava/lang/String;DDDIZ)V");
    state.finishTextDrawingMethod =
        env->GetStaticMethodID(state.graphicsClass, "finishTextDrawing", "()Landroid/graphics/Bitmap;");
    clearExceptionIfNeeded(env);
}

} // namespace android

namespace detail::android {

namespace {

struct RegisteredFont {
    FontKey key;
    int javaId = -1;
};

struct FontTable {
    std::mutex mutex;
    std::unordered_map<FontKey, int, FontKeyHash> byKey;
    std::vector<RegisteredFont> entries;
};

FontTable &fontTable() {
    static FontTable table;
    return table;
}

FontKey lookupFontKey(int slot) {
    FontTable &table = fontTable();
    std::lock_guard<std::mutex> lock(table.mutex);
    if (slot >= 0 && static_cast<size_t>(slot) < table.entries.size()) {
        return table.entries[static_cast<size_t>(slot)].key;
    }
    return {"", 17.0, 400, false};
}

int resolveJavaFont(JNIEnv *env, int slot) {
    BridgeState &state = bridgeState();
    if (!env || !state.graphicsClass || !state.registerFontMethod || slot < 0) {
        return -1;
    }
    FontKey key;
    {
        FontTable &table = fontTable();
        std::lock_guard<std::mutex> lock(table.mutex);
        if (static_cast<size_t>(slot) >= table.entries.size()) {
            return -1;
        }
        if (table.entries[static_cast<size_t>(slot)].javaId >= 0) {
            return table.entries[static_cast<size_t>(slot)].javaId;
        }
        key = table.entries[static_cast<size_t>(slot)].key;
    }
    jstring jFamily = env->NewStringUTF(key.family.c_str());
    const jint javaId = env->CallStaticIntMethod(
        state.graphicsClass,
        state.registerFontMethod,
        jFamily,
        static_cast<jdouble>(key.pointSize),
        static_cast<jint>(key.weight),
        key.italic ? JNI_TRUE : JNI_FALSE
    );
    env->DeleteLocalRef(jFamily);
    clearExceptionIfNeeded(env);
    {
        FontTable &table = fontTable();
        std::lock_guard<std::mutex> lock(table.mutex);
        if (static_cast<size_t>(slot) < table.entries.size()) {
            table.entries[static_cast<size_t>(slot)].javaId = static_cast<int>(javaId);
        }
    }
    return static_cast<int>(javaId);
}

bool isHighSurrogate(char16_t ch) {
    return ch >= 0xD800 && ch <= 0xDBFF;
}

bool isLowSurrogate(char16_t ch) {
    return ch >= 0xDC00 && ch <= 0xDFFF;
}

bool isIdeographicCodeUnit(char16_t ch) {
    return (ch >= 0x2E80 && ch <= 0x9FFF) || (ch >= 0xAC00 && ch <= 0xD7AF) ||
           (ch >= 0xF900 && ch <= 0xFAFF) || (ch >= 0xFF00 && ch <= 0xFFEF);
}

struct HeadlessCanvas {
    size_t width = 0;
    size_t height = 0;
    double scale = 1.0;
    double originX = 0.0;
    double originY = 0.0;
    double clipWidth = 0.0;
    double clipHeight = 0.0;
    std::vector<uint8_t> pixels;
};

HeadlessCanvas &headlessCanvas() {
    thread_local HeadlessCanvas canvas;
    return canvas;
}

double fallbackCodePointAdvance(char32_t cp, double pointSize, int weight) {
    if (cp == '\n' || cp == '\r' || cp == 0x200B || cp == 0x200C || cp == 0x200D ||
        (cp >= 0x0300 && cp <= 0x036F) || (cp >= 0xFE00 && cp <= 0xFE0F)) {
        return 0.0;
    }
    const double weightScale = 1.0 + static_cast<double>(std::max(0, weight - 400)) * 0.00025;
    if (cp == ' ' || cp == '\t') {
        return pointSize * 0.28 * weightScale;
    }
    if (cp == '.' || cp == ',' || cp == ':' || cp == ';' || cp == '!' || cp == '|' || cp == '\'' ||
        cp == 'i' || cp == 'l' || cp == 'I') {
        return pointSize * 0.30 * weightScale;
    }
    if (cp == 'M' || cp == 'W' || cp == 'm' || cp == 'w') {
        return pointSize * 0.635 * weightScale;
    }
    if ((cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xAC00 && cp <= 0xD7AF) || (cp >= 0xF900 && cp <= 0xFAFF) ||
        (cp >= 0xFF00 && cp <= 0xFFEF) || cp >= 0x1F000) {
        return pointSize * 1.0;
    }
    return pointSize * 0.56 * weightScale;
}

bool equalsAsciiIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        const char ca = (a[i] >= 'A' && a[i] <= 'Z') ? static_cast<char>(a[i] + ('a' - 'A')) : a[i];
        const char cb = (b[i] >= 'A' && b[i] <= 'Z') ? static_cast<char>(b[i] + ('a' - 'A')) : b[i];
        if (ca != cb) {
            return false;
        }
    }
    return true;
}

} // namespace

bool isAvailable() {
    BridgeState &state = bridgeState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.vm != nullptr && state.graphicsClass != nullptr && state.registerFontMethod != nullptr;
}

int fontIndex(const std::string &family, double pointSize, int weight, bool italic) {
    const FontKey key{family, pointSize, weight, italic};
    int slot = -1;
    {
        FontTable &table = fontTable();
        std::lock_guard<std::mutex> lock(table.mutex);
        const auto found = table.byKey.find(key);
        if (found != table.byKey.end()) {
            slot = found->second;
        } else {
            slot = static_cast<int>(table.entries.size());
            table.entries.push_back({key, -1});
            table.byKey.emplace(key, slot);
        }
    }
    if (JNIEnv *env = currentEnv()) {
        (void)resolveJavaFont(env, slot);
    }
    return slot;
}

bool hasNamedFont(const std::string &name) {
    if (name.empty()) {
        return false;
    }
    JNIEnv *env = currentEnv();
    BridgeState &state = bridgeState();
    if (!env || !state.graphicsClass || !state.hasNamedFontMethod) {
        static constexpr const char *kKnownFamilies[] = {
            "sans-serif",
            "serif",
            "monospace",
            "helvetica",
            "helvetica neue",
            "arial",
            "roboto",
            "times",
            "times new roman",
            "courier",
            "courier new",
        };
        for (const char *candidate : kKnownFamilies) {
            if (equalsAsciiIgnoreCase(name, candidate)) {
                return true;
            }
        }
        return false;
    }
    jstring jName = env->NewStringUTF(name.c_str());
    const jboolean result =
        env->CallStaticBooleanMethod(state.graphicsClass, state.hasNamedFontMethod, jName);
    env->DeleteLocalRef(jName);
    clearExceptionIfNeeded(env);
    return result == JNI_TRUE;
}

FontMetrics fontMetrics(int font) {
    JNIEnv *env = currentEnv();
    BridgeState &state = bridgeState();
    const int javaFont = resolveJavaFont(env, font);
    if (!env || !state.graphicsClass || !state.fontMetricsMethod || javaFont < 0) {
        const double size = lookupFontKey(font).pointSize;
        return {
            size * 0.9521484375,
            size * 0.2412109375,
            size * 0.70458984375,
            size * 0.5263671875,
        };
    }
    jdoubleArray array = env->NewDoubleArray(4);
    env->CallStaticVoidMethod(
        state.graphicsClass, state.fontMetricsMethod, static_cast<jint>(javaFont), array
    );
    clearExceptionIfNeeded(env);
    jdouble values[4] = {};
    env->GetDoubleArrayRegion(array, 0, 4, values);
    env->DeleteLocalRef(array);
    return {values[0], values[1], values[2], values[3]};
}

double measure(int font, const char16_t *text, size_t length, double kern) {
    if (length == 0 || font < 0) {
        return 0;
    }
    JNIEnv *env = currentEnv();
    BridgeState &state = bridgeState();
    const int javaFont = resolveJavaFont(env, font);
    if (!env || !state.graphicsClass || !state.measureTextMethod || javaFont < 0) {
        const FontKey key = lookupFontKey(font);
        double total = 0.0;
        size_t index = 0;
        while (index < length) {
            char32_t cp = text[index];
            size_t step = 1;
            if (isHighSurrogate(text[index]) && index + 1 < length && isLowSurrogate(text[index + 1])) {
                cp = 0x10000 + (((static_cast<char32_t>(text[index]) - 0xD800) << 10) |
                                (static_cast<char32_t>(text[index + 1]) - 0xDC00));
                step = 2;
            }
            total += fallbackCodePointAdvance(cp, key.pointSize, key.weight) + kern;
            index += step;
        }
        return std::max(0.0, total);
    }
    jstring string = env->NewString(reinterpret_cast<const jchar *>(text), static_cast<jsize>(length));
    const jdouble width = env->CallStaticDoubleMethod(
        state.graphicsClass,
        state.measureTextMethod,
        static_cast<jint>(javaFont),
        string,
        static_cast<jdouble>(kern)
    );
    env->DeleteLocalRef(string);
    clearExceptionIfNeeded(env);
    return static_cast<double>(width);
}

std::vector<uint8_t> segment(const char16_t *text, size_t length) {
    std::vector<uint8_t> flags(length + 1, 0);
    JNIEnv *env = currentEnv();
    BridgeState &state = bridgeState();
    if (!env || !state.graphicsClass || !state.segmentTextMethod) {
        flags[0] = GraphemeBoundary;
        flags[length] = GraphemeBoundary;
        for (size_t index = 1; index < length; ++index) {
            const char16_t prev = text[index - 1];
            const char16_t curr = text[index];
            if (isHighSurrogate(prev) && isLowSurrogate(curr)) {
                continue;
            }
            if (prev == 0x200D || curr == 0x200D || (curr >= 0x0300 && curr <= 0x036F) ||
                (curr >= 0xFE00 && curr <= 0xFE0F)) {
                continue;
            }
            flags[index] |= GraphemeBoundary;
            const bool spaceBefore = prev == ' ' || prev == '\t' || prev == 0x3000;
            const bool spaceAfter = curr == ' ' || curr == '\t' || curr == 0x3000;
            if (!spaceAfter && (spaceBefore || prev == '-' || prev == '/' || isIdeographicCodeUnit(prev) ||
                                isIdeographicCodeUnit(curr))) {
                flags[index] |= LineBreakOpportunity;
            }
        }
        return flags;
    }
    jstring string = env->NewString(reinterpret_cast<const jchar *>(text), static_cast<jsize>(length));
    jbyteArray out = env->NewByteArray(static_cast<jsize>(length + 1));
    env->CallStaticVoidMethod(state.graphicsClass, state.segmentTextMethod, string, out);
    clearExceptionIfNeeded(env);
    env->GetByteArrayRegion(out, 0, static_cast<jsize>(length + 1), reinterpret_cast<jbyte *>(flags.data()));
    env->DeleteLocalRef(out);
    env->DeleteLocalRef(string);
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
    JNIEnv *env = currentEnv();
    BridgeState &state = bridgeState();
    if (!env || !state.graphicsClass || !state.beginTextDrawingMethod) {
        HeadlessCanvas &canvas = headlessCanvas();
        canvas.width = width;
        canvas.height = height;
        canvas.scale = scale;
        canvas.originX = originX;
        canvas.originY = originY;
        canvas.clipWidth = clipWidth;
        canvas.clipHeight = clipHeight;
        canvas.pixels.assign(width * height * 4, 0);
        return;
    }
    env->CallStaticVoidMethod(
        state.graphicsClass,
        state.beginTextDrawingMethod,
        static_cast<jint>(width),
        static_cast<jint>(height),
        static_cast<jdouble>(scale),
        static_cast<jdouble>(originX),
        static_cast<jdouble>(originY),
        static_cast<jdouble>(clipWidth),
        static_cast<jdouble>(clipHeight)
    );
    clearExceptionIfNeeded(env);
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
    if (length == 0 || font < 0) {
        return;
    }
    JNIEnv *env = currentEnv();
    BridgeState &state = bridgeState();
    const int javaFont = resolveJavaFont(env, font);
    if (!env || !state.graphicsClass || !state.drawTextMethod || javaFont < 0) {
        HeadlessCanvas &canvas = headlessCanvas();
        if (canvas.width == 0 || canvas.height == 0 || color.alpha <= 0.0) {
            return;
        }
        const FontKey key = lookupFontKey(font);
        const double ascent = key.pointSize * 0.70;
        const double descent = key.pointSize * 0.18;
        const double a = std::clamp(color.alpha, 0.0, 1.0);
        const auto bByte = static_cast<uint8_t>(std::lround(std::clamp(color.blue, 0.0, 1.0) * a * 255.0));
        const auto gByte = static_cast<uint8_t>(std::lround(std::clamp(color.green, 0.0, 1.0) * a * 255.0));
        const auto rByte = static_cast<uint8_t>(std::lround(std::clamp(color.red, 0.0, 1.0) * a * 255.0));
        const auto aByte = static_cast<uint8_t>(std::lround(a * 255.0));

        const int clipX0 = std::max(0, static_cast<int>(std::floor(-canvas.originX)));
        const int clipY0 = std::max(0, static_cast<int>(std::floor(-canvas.originY)));
        const int clipX1 = std::min(
            static_cast<int>(canvas.width),
            static_cast<int>(std::ceil(canvas.clipWidth * canvas.scale - canvas.originX))
        );
        const int clipY1 = std::min(
            static_cast<int>(canvas.height),
            static_cast<int>(std::ceil(canvas.clipHeight * canvas.scale - canvas.originY))
        );

        double penX = x;
        size_t index = 0;
        while (index < length) {
            char32_t cp = text[index];
            size_t step = 1;
            if (isHighSurrogate(text[index]) && index + 1 < length && isLowSurrogate(text[index + 1])) {
                cp = 0x10000 + (((static_cast<char32_t>(text[index]) - 0xD800) << 10) |
                                (static_cast<char32_t>(text[index + 1]) - 0xDC00));
                step = 2;
            }
            const double adv = fallbackCodePointAdvance(cp, key.pointSize, key.weight);
            if (cp != ' ' && cp != '\t' && cp != '\n' && cp != '\r' && adv > 0.0) {
                const int px0 = std::max(
                    clipX0, static_cast<int>(std::floor((penX + adv * 0.08) * canvas.scale - canvas.originX))
                );
                const int px1 = std::min(
                    clipX1, static_cast<int>(std::ceil((penX + adv * 0.92) * canvas.scale - canvas.originX))
                );
                const int py0 = std::max(
                    clipY0, static_cast<int>(std::floor((y - ascent) * canvas.scale - canvas.originY))
                );
                const int py1 = std::min(
                    clipY1, static_cast<int>(std::ceil((y + descent) * canvas.scale - canvas.originY))
                );
                for (int py = py0; py < py1; ++py) {
                    for (int px = px0; px < px1; ++px) {
                        uint8_t *dst = canvas.pixels.data() +
                                       (static_cast<size_t>(py) * canvas.width + static_cast<size_t>(px)) * 4;
                        dst[0] = bByte;
                        dst[1] = gByte;
                        dst[2] = rByte;
                        dst[3] = aByte;
                    }
                }
            }
            penX += adv + kern;
            index += step;
        }
        return;
    }
    jstring string = env->NewString(reinterpret_cast<const jchar *>(text), static_cast<jsize>(length));
    env->CallStaticVoidMethod(
        state.graphicsClass,
        state.drawTextMethod,
        static_cast<jint>(javaFont),
        string,
        static_cast<jdouble>(kern),
        static_cast<jdouble>(x),
        static_cast<jdouble>(y),
        static_cast<jint>(packColorARGB(color)),
        rightToLeft ? JNI_TRUE : JNI_FALSE
    );
    env->DeleteLocalRef(string);
    clearExceptionIfNeeded(env);
}

std::vector<uint8_t> finishDrawing(size_t width, size_t height) {
    JNIEnv *env = currentEnv();
    BridgeState &state = bridgeState();
    if (!env || !state.graphicsClass || !state.finishTextDrawingMethod) {
        HeadlessCanvas &canvas = headlessCanvas();
        if (canvas.pixels.size() == width * height * 4) {
            return std::move(canvas.pixels);
        }
        return std::vector<uint8_t>(width * height * 4, 0);
    }
    std::vector<uint8_t> pixels(width * height * 4, 0);
    jobject bitmap = env->CallStaticObjectMethod(state.graphicsClass, state.finishTextDrawingMethod);
    clearExceptionIfNeeded(env);
    if (!bitmap) {
        return pixels;
    }
    AndroidBitmapInfo info{};
    void *address = nullptr;
    if (AndroidBitmap_getInfo(env, bitmap, &info) == ANDROID_BITMAP_RESULT_SUCCESS &&
        info.format == ANDROID_BITMAP_FORMAT_RGBA_8888 && info.width >= width && info.height >= height &&
        AndroidBitmap_lockPixels(env, bitmap, &address) == ANDROID_BITMAP_RESULT_SUCCESS &&
        address != nullptr) {
        const auto *sourceBase = static_cast<const uint8_t *>(address);
        for (size_t row = 0; row < height; ++row) {
            const uint8_t *src = sourceBase + row * info.stride;
            uint8_t *dst = pixels.data() + row * width * 4;
            for (size_t col = 0; col < width; ++col) {
                const uint8_t alpha = src[col * 4 + 3];
                if (alpha != 0) {
                    dst[col * 4 + 0] = src[col * 4 + 2];
                    dst[col * 4 + 1] = src[col * 4 + 1];
                    dst[col * 4 + 2] = src[col * 4 + 0];
                    dst[col * 4 + 3] = alpha;
                }
            }
        }
        AndroidBitmap_unlockPixels(env, bitmap);
    }
    env->DeleteLocalRef(bitmap);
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
    return character >= 0x00C0 && !isRightToLeft(character) &&
           !(character >= 0x2000 && character <= 0x2BFF) && !(character >= 0x3000 && character <= 0x303F) &&
           !(character >= 0xFE00 && character <= 0xFE0F) && !(character >= 0x1F000 && character <= 0x1FFFF);
}

} // namespace detail::android

} // namespace typeset
