//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Gallery/Drawing/GalleryCanvas.h"
#include "Platform/Android/Internal/AndroidGraphicsBridge.h"
#include "Scene/ImageContent.h"
#include <android/bitmap.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

int packGalleryColorARGB(GalleryColor color) {
    const auto channel = [](double value) -> uint32_t {
        return static_cast<uint32_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
    };
    const uint32_t a = channel(color.alpha);
    const uint32_t r = channel(color.red);
    const uint32_t g = channel(color.green);
    const uint32_t b = channel(color.blue);
    return static_cast<int>((a << 24) | (r << 16) | (g << 8) | b);
}

class PixelSource final : public ipr::ImageSource {
    public:
    PixelSource(size_t width, size_t height, std::vector<uint8_t> pixels)
        : width_(width), height_(height), pixels_(std::move(pixels)) {}

    ipr::Size pixelSize() const override {
        return {static_cast<double>(width_), static_cast<double>(height_)};
    }

    bool rasterize(
        size_t width, size_t height, ipr::Size contentSize, std::vector<uint8_t> &pixels
    ) const override {
        if (contentSize != pixelSize() || width < width_ || height < height_) {
            return false;
        }
        pixels.assign(width * height * 4, 0);
        for (size_t row = 0; row < height_; ++row) {
            std::memcpy(pixels.data() + row * width * 4, pixels_.data() + row * width_ * 4, width_ * 4);
        }
        return true;
    }

    private:
    size_t width_;
    size_t height_;
    std::vector<uint8_t> pixels_;
};

class AndroidGalleryCanvas final : public GalleryCanvas {
    public:
    void fillRect(ipr::Rect rect, GalleryColor color) override {
        fill(false, rect, color);
    }

    void fillEllipse(ipr::Rect rect, GalleryColor color) override {
        fill(true, rect, color);
    }

    void drawImage(const std::shared_ptr<const uiui::Image> &image, ipr::Rect frame) override {
        if (!image) {
            return;
        }
        std::vector<uint8_t> bgra;
        const auto size = image->pixelSize();
        if (!(size.width >= 1.0) || !(size.height >= 1.0) ||
            !image->source()->rasterize(
                static_cast<size_t>(size.width), static_cast<size_t>(size.height), size, bgra
            )) {
            return;
        }
        JNIEnv *env = uiui::android::currentJNIEnv();
        jclass bridge = uiui::android::graphicsBridgeClass();
        if (!env || !bridge) {
            return;
        }
        jmethodID createMethod = env->GetStaticMethodID(
            bridge, "createPremultipliedBitmapFromBGRA", "([BII)Landroid/graphics/Bitmap;"
        );
        jmethodID drawMethod =
            env->GetStaticMethodID(bridge, "drawGalleryImage", "(Landroid/graphics/Bitmap;DDDD)V");
        if (!createMethod || !drawMethod) {
            uiui::android::clearJNIException(env);
            return;
        }
        jbyteArray bytes = env->NewByteArray(static_cast<jsize>(bgra.size()));
        if (!bytes) {
            return;
        }
        env->SetByteArrayRegion(
            bytes, 0, static_cast<jsize>(bgra.size()), reinterpret_cast<const jbyte *>(bgra.data())
        );
        jobject bitmap = env->CallStaticObjectMethod(
            bridge, createMethod, bytes, static_cast<jint>(size.width), static_cast<jint>(size.height)
        );
        env->DeleteLocalRef(bytes);
        uiui::android::clearJNIException(env);
        if (!bitmap) {
            return;
        }
        env->CallStaticVoidMethod(
            bridge,
            drawMethod,
            bitmap,
            static_cast<jdouble>(frame.origin.x),
            static_cast<jdouble>(frame.origin.y),
            static_cast<jdouble>(frame.size.width),
            static_cast<jdouble>(frame.size.height)
        );
        env->DeleteLocalRef(bitmap);
        uiui::android::clearJNIException(env);
    }

    private:
    static void fill(bool ellipse, ipr::Rect rect, GalleryColor color) {
        JNIEnv *env = uiui::android::currentJNIEnv();
        jclass bridge = uiui::android::graphicsBridgeClass();
        if (!env || !bridge) {
            return;
        }
        jmethodID method = env->GetStaticMethodID(bridge, "fillGalleryShape", "(ZDDDDI)V");
        if (!method) {
            uiui::android::clearJNIException(env);
            return;
        }
        env->CallStaticVoidMethod(
            bridge,
            method,
            ellipse ? JNI_TRUE : JNI_FALSE,
            static_cast<jdouble>(rect.origin.x),
            static_cast<jdouble>(rect.origin.y),
            static_cast<jdouble>(rect.size.width),
            static_cast<jdouble>(rect.size.height),
            static_cast<jint>(packGalleryColorARGB(color))
        );
        uiui::android::clearJNIException(env);
    }
};

} // namespace

std::shared_ptr<ipr::ImageContent>
makeGalleryImageContent(ipr::Size size, const std::function<void(GalleryCanvas &)> &draw) {
    const double scale = 3.0;
    const auto width = static_cast<size_t>(std::max(1.0, std::ceil(size.width * scale)));
    const auto height = static_cast<size_t>(std::max(1.0, std::ceil(size.height * scale)));
    std::vector<uint8_t> pixels(width * height * 4, 0);

    JNIEnv *env = uiui::android::currentJNIEnv();
    jclass bridge = uiui::android::graphicsBridgeClass();
    if (env && bridge) {
        jmethodID beginMethod = env->GetStaticMethodID(bridge, "beginGalleryCanvas", "(IID)V");
        jmethodID finishMethod =
            env->GetStaticMethodID(bridge, "finishGalleryCanvas", "()Landroid/graphics/Bitmap;");
        if (beginMethod && finishMethod) {
            env->CallStaticVoidMethod(
                bridge,
                beginMethod,
                static_cast<jint>(width),
                static_cast<jint>(height),
                static_cast<jdouble>(scale)
            );
            uiui::android::clearJNIException(env);

            AndroidGalleryCanvas canvas;
            if (draw) {
                draw(canvas);
            }

            jobject bitmap = env->CallStaticObjectMethod(bridge, finishMethod);
            uiui::android::clearJNIException(env);
            if (bitmap) {
                AndroidBitmapInfo info{};
                void *address = nullptr;
                if (AndroidBitmap_getInfo(env, bitmap, &info) == ANDROID_BITMAP_RESULT_SUCCESS &&
                    info.format == ANDROID_BITMAP_FORMAT_RGBA_8888 && info.width >= width &&
                    info.height >= height &&
                    AndroidBitmap_lockPixels(env, bitmap, &address) == ANDROID_BITMAP_RESULT_SUCCESS &&
                    address != nullptr) {
                    const auto *srcBase = static_cast<const uint8_t *>(address);
                    for (size_t row = 0; row < height; ++row) {
                        const uint8_t *src = srcBase + row * info.stride;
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
            }
        } else {
            uiui::android::clearJNIException(env);
        }
    }

    auto result =
        std::make_shared<ipr::ImageContent>(std::make_shared<PixelSource>(width, height, std::move(pixels)));
    result->setScale(scale);
    return result;
}
