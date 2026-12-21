//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/ImageDecoder.h"
#include "Platform/Android/Internal/AndroidGraphicsBridge.h"
#include <android/bitmap.h>
#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace uiui::detail {

namespace {

class DecodedImageSource final : public ipr::ImageSource {
    public:
    DecodedImageSource(size_t width, size_t height, std::vector<uint8_t> pixels, bool opaque)
        : width_(width), height_(height), pixels_(std::move(pixels)), opaque_(opaque) {}

    ipr::Size pixelSize() const override {
        return {static_cast<double>(width_), static_cast<double>(height_)};
    }

    bool isOpaque() const override {
        return opaque_;
    }

    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override {
        if (contentSize != pixelSize() || width < width_ || height < height_ || width > SIZE_MAX / 4 ||
            height > SIZE_MAX / (width * 4)) {
            return false;
        }
        if (width == width_ && height == height_) {
            pixels = pixels_;
            return true;
        }
        pixels.assign(width * height * 4, 0);
        for (size_t y = 0; y < height_; ++y) {
            std::memcpy(pixels.data() + y * width * 4, pixels_.data() + y * width_ * 4, width_ * 4);
        }
        return true;
    }

    bool rasterizeRegion(ipr::Rect region, std::vector<uint8_t> &pixels) const override {
        if (!(region.origin.x >= 0) || !(region.origin.y >= 0) || !(region.size.width >= 1) ||
            !(region.size.height >= 1) || region.origin.x + region.size.width > static_cast<double>(width_) ||
            region.origin.y + region.size.height > static_cast<double>(height_) ||
            region.origin.x != std::floor(region.origin.x) ||
            region.origin.y != std::floor(region.origin.y) ||
            region.size.width != std::floor(region.size.width) ||
            region.size.height != std::floor(region.size.height)) {
            return false;
        }
        const auto x = static_cast<size_t>(region.origin.x);
        const auto y = static_cast<size_t>(region.origin.y);
        const auto width = static_cast<size_t>(region.size.width);
        const auto height = static_cast<size_t>(region.size.height);
        pixels.resize(width * height * 4);
        for (size_t row = 0; row < height; ++row) {
            std::memcpy(
                pixels.data() + row * width * 4, pixels_.data() + ((y + row) * width_ + x) * 4, width * 4
            );
        }
        return true;
    }

    private:
    size_t width_;
    size_t height_;
    std::vector<uint8_t> pixels_;
    bool opaque_;
};

struct NDKImageDecoderSymbols {
    using CreateFn = int (*)(const void *, size_t, void **);
    using DeleteFn = void (*)(void *);
    using GetHeaderFn = const void *(*)(const void *);
    using GetDimFn = int32_t (*)(const void *);
    using SetFormatFn = int (*)(void *, int32_t);
    using DecodeFn = int (*)(void *, void *, size_t, size_t);

    CreateFn createFromBuffer = nullptr;
    DeleteFn deleteDecoder = nullptr;
    GetHeaderFn getHeaderInfo = nullptr;
    GetDimFn getWidth = nullptr;
    GetDimFn getHeight = nullptr;
    SetFormatFn setBitmapFormat = nullptr;
    DecodeFn decodeImage = nullptr;
    bool available = false;
};

const NDKImageDecoderSymbols &ndkImageDecoder() {
    static const NDKImageDecoderSymbols symbols = [] {
        NDKImageDecoderSymbols loaded;
        void *lib = dlopen("libjnigraphics.so", RTLD_NOW | RTLD_LOCAL);
        if (!lib) {
            lib = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
        }
        if (!lib) {
            return loaded;
        }
        loaded.createFromBuffer =
            reinterpret_cast<NDKImageDecoderSymbols::CreateFn>(dlsym(lib, "AImageDecoder_createFromBuffer"));
        loaded.deleteDecoder =
            reinterpret_cast<NDKImageDecoderSymbols::DeleteFn>(dlsym(lib, "AImageDecoder_delete"));
        loaded.getHeaderInfo =
            reinterpret_cast<NDKImageDecoderSymbols::GetHeaderFn>(dlsym(lib, "AImageDecoder_getHeaderInfo"));
        loaded.getWidth = reinterpret_cast<NDKImageDecoderSymbols::GetDimFn>(
            dlsym(lib, "AImageDecoderHeaderInfo_getWidth")
        );
        loaded.getHeight = reinterpret_cast<NDKImageDecoderSymbols::GetDimFn>(
            dlsym(lib, "AImageDecoderHeaderInfo_getHeight")
        );
        loaded.setBitmapFormat = reinterpret_cast<NDKImageDecoderSymbols::SetFormatFn>(
            dlsym(lib, "AImageDecoder_setAndroidBitmapFormat")
        );
        loaded.decodeImage =
            reinterpret_cast<NDKImageDecoderSymbols::DecodeFn>(dlsym(lib, "AImageDecoder_decodeImage"));
        loaded.available = loaded.createFromBuffer && loaded.deleteDecoder && loaded.getHeaderInfo &&
                           loaded.getWidth && loaded.getHeight && loaded.setBitmapFormat &&
                           loaded.decodeImage;
        return loaded;
    }();
    return symbols;
}

std::shared_ptr<const ipr::ImageSource> decodeWithNDK(std::span<const uint8_t> data) {
    const NDKImageDecoderSymbols &api = ndkImageDecoder();
    if (!api.available) {
        return nullptr;
    }
    void *decoder = nullptr;
    if (api.createFromBuffer(data.data(), data.size(), &decoder) != 0 || !decoder) {
        return nullptr;
    }
    const std::unique_ptr<void, NDKImageDecoderSymbols::DeleteFn> guard(decoder, api.deleteDecoder);
    const void *header = api.getHeaderInfo(decoder);
    if (!header) {
        return nullptr;
    }
    const int32_t w = api.getWidth(header);
    const int32_t h = api.getHeight(header);
    if (w <= 0 || h <= 0 || static_cast<double>(w) * static_cast<double>(h) > 16 * 1024 * 1024) {
        return nullptr;
    }
    if (api.setBitmapFormat(decoder, ANDROID_BITMAP_FORMAT_RGBA_8888) != 0) {
        return nullptr;
    }
    const auto width = static_cast<size_t>(w);
    const auto height = static_cast<size_t>(h);
    std::vector<uint8_t> pixels(width * height * 4);
    if (api.decodeImage(decoder, pixels.data(), width * 4, pixels.size()) != 0) {
        return nullptr;
    }
    bool opaque = true;
    const size_t count = width * height;
    for (size_t index = 0; index < count; ++index) {
        uint8_t *p = pixels.data() + index * 4;
        const uint8_t alpha = p[3];
        if (alpha == 0) {
            p[0] = 0;
            p[1] = 0;
            p[2] = 0;
            opaque = false;
        } else {
            if (alpha != 255) {
                opaque = false;
            }
            std::swap(p[0], p[2]);
        }
    }
    return std::make_shared<DecodedImageSource>(width, height, std::move(pixels), opaque);
}

std::shared_ptr<const ipr::ImageSource> decodeWithJNI(std::span<const uint8_t> data) {
    JNIEnv *env = android::currentJNIEnv();
    jclass bridge = android::graphicsBridgeClass();
    if (!env || !bridge) {
        return nullptr;
    }
    jmethodID method = env->GetStaticMethodID(bridge, "decodeBitmap", "([B)Landroid/graphics/Bitmap;");
    if (!method) {
        android::clearJNIException(env);
        return nullptr;
    }
    jbyteArray bytes = env->NewByteArray(static_cast<jsize>(data.size()));
    if (!bytes) {
        return nullptr;
    }
    env->SetByteArrayRegion(
        bytes, 0, static_cast<jsize>(data.size()), reinterpret_cast<const jbyte *>(data.data())
    );
    jobject bitmap = env->CallStaticObjectMethod(bridge, method, bytes);
    env->DeleteLocalRef(bytes);
    android::clearJNIException(env);
    if (!bitmap) {
        return nullptr;
    }
    AndroidBitmapInfo info{};
    void *address = nullptr;
    std::shared_ptr<const ipr::ImageSource> result;
    if (AndroidBitmap_getInfo(env, bitmap, &info) == ANDROID_BITMAP_RESULT_SUCCESS &&
        info.format == ANDROID_BITMAP_FORMAT_RGBA_8888 && info.width > 0 && info.height > 0 &&
        static_cast<double>(info.width) * static_cast<double>(info.height) <= 16 * 1024 * 1024 &&
        AndroidBitmap_lockPixels(env, bitmap, &address) == ANDROID_BITMAP_RESULT_SUCCESS &&
        address != nullptr) {
        const auto width = static_cast<size_t>(info.width);
        const auto height = static_cast<size_t>(info.height);
        std::vector<uint8_t> pixels(width * height * 4);
        bool opaque = true;
        const auto *srcBase = static_cast<const uint8_t *>(address);
        for (size_t row = 0; row < height; ++row) {
            const uint8_t *src = srcBase + row * info.stride;
            uint8_t *dst = pixels.data() + row * width * 4;
            for (size_t col = 0; col < width; ++col) {
                const uint8_t alpha = src[col * 4 + 3];
                if (alpha == 0) {
                    dst[col * 4 + 0] = 0;
                    dst[col * 4 + 1] = 0;
                    dst[col * 4 + 2] = 0;
                    dst[col * 4 + 3] = 0;
                    opaque = false;
                } else {
                    if (alpha != 255) {
                        opaque = false;
                    }
                    dst[col * 4 + 0] = src[col * 4 + 2];
                    dst[col * 4 + 1] = src[col * 4 + 1];
                    dst[col * 4 + 2] = src[col * 4 + 0];
                    dst[col * 4 + 3] = alpha;
                }
            }
        }
        AndroidBitmap_unlockPixels(env, bitmap);
        result = std::make_shared<DecodedImageSource>(width, height, std::move(pixels), opaque);
    }
    env->DeleteLocalRef(bitmap);
    return result;
}

} // namespace

std::shared_ptr<const ipr::ImageSource> decodeImage(std::span<const uint8_t> data) {
    if (data.empty() || data.size() > 64 * 1024 * 1024) {
        return nullptr;
    }
    if (auto source = decodeWithNDK(data)) {
        return source;
    }
    return decodeWithJNI(data);
}

} // namespace uiui::detail
