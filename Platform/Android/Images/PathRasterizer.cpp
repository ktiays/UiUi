//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Images/Internal/PathRasterizer.h"
#include "Platform/Android/Internal/AndroidGraphicsBridge.h"
#include <android/bitmap.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace uiui::detail {

namespace {

struct Segment {
    double x0;
    double y0;
    double x1;
    double y1;
};

void appendLine(std::vector<Segment> &segments, double x0, double y0, double x1, double y1) {
    if (y0 != y1) {
        segments.push_back({x0, y0, x1, y1});
    }
}

void flattenQuad(
    std::vector<Segment> &segments,
    double x0,
    double y0,
    double cx,
    double cy,
    double x1,
    double y1,
    int depth = 0
) {
    const double dx = x0 - 2.0 * cx + x1;
    const double dy = y0 - 2.0 * cy + y1;
    if (depth >= 8 || (dx * dx + dy * dy) <= 0.0625) {
        appendLine(segments, x0, y0, x1, y1);
        return;
    }
    const double x01 = 0.5 * (x0 + cx);
    const double y01 = 0.5 * (y0 + cy);
    const double x12 = 0.5 * (cx + x1);
    const double y12 = 0.5 * (cy + y1);
    const double xm = 0.5 * (x01 + x12);
    const double ym = 0.5 * (y01 + y12);
    flattenQuad(segments, x0, y0, x01, y01, xm, ym, depth + 1);
    flattenQuad(segments, xm, ym, x12, y12, x1, y1, depth + 1);
}

void flattenCubic(
    std::vector<Segment> &segments,
    double x0,
    double y0,
    double c1x,
    double c1y,
    double c2x,
    double c2y,
    double x1,
    double y1,
    int depth = 0
) {
    const double ux = 3.0 * c1x - 2.0 * x0 - x1;
    const double uy = 3.0 * c1y - 2.0 * y0 - y1;
    const double vx = 3.0 * c2x - x0 - 2.0 * x1;
    const double vy = 3.0 * c2y - y0 - 2.0 * y1;
    if (depth >= 8 || (std::max(ux * ux, vx * vx) + std::max(uy * uy, vy * vy)) <= 0.125) {
        appendLine(segments, x0, y0, x1, y1);
        return;
    }
    const double x01 = 0.5 * (x0 + c1x);
    const double y01 = 0.5 * (y0 + c1y);
    const double x12 = 0.5 * (c1x + c2x);
    const double y12 = 0.5 * (c1y + c2y);
    const double x23 = 0.5 * (c2x + x1);
    const double y23 = 0.5 * (c2y + y1);
    const double x012 = 0.5 * (x01 + x12);
    const double y012 = 0.5 * (y01 + y12);
    const double x123 = 0.5 * (x12 + x23);
    const double y123 = 0.5 * (y12 + y23);
    const double xm = 0.5 * (x012 + x123);
    const double ym = 0.5 * (y012 + y123);
    flattenCubic(segments, x0, y0, x01, y01, x012, y012, xm, ym, depth + 1);
    flattenCubic(segments, xm, ym, x123, y123, x23, y23, x1, y1, depth + 1);
}

bool rasterizeSoftwareFallback(
    const VectorGlyph &glyph,
    double originX,
    double originY,
    double scaleX,
    double scaleY,
    size_t width,
    size_t height,
    std::vector<uint8_t> &pixels
) {
    constexpr size_t kSubsamples = 4;
    const size_t subW = width * kSubsamples;
    const size_t subH = height * kSubsamples;
    std::vector<uint8_t> mask(subW * subH, 0);

    const auto mapX = [&](float gx) {
        return (originX + static_cast<double>(gx) * scaleX) * static_cast<double>(kSubsamples);
    };
    const auto mapY = [&](float gy) {
        return (static_cast<double>(height) - originY - static_cast<double>(gy) * scaleY) *
               static_cast<double>(kSubsamples);
    };

    std::vector<Segment> segments;
    std::vector<std::pair<double, int>> crossings;

    for (const auto &layer : glyph.layers) {
        segments.clear();
        size_t ptIndex = 0;
        double startX = 0.0;
        double startY = 0.0;
        double curX = 0.0;
        double curY = 0.0;
        bool hasStart = false;

        for (const VectorGlyph::Verb verb : layer.verbs) {
            if (verb == VectorGlyph::Verb::Move) {
                if (hasStart) {
                    appendLine(segments, curX, curY, startX, startY);
                }
                if (ptIndex + 2 > layer.points.size()) {
                    break;
                }
                startX = mapX(layer.points[ptIndex]);
                startY = mapY(layer.points[ptIndex + 1]);
                curX = startX;
                curY = startY;
                ptIndex += 2;
                hasStart = true;
            } else if (verb == VectorGlyph::Verb::Line) {
                if (ptIndex + 2 > layer.points.size()) {
                    break;
                }
                const double nx = mapX(layer.points[ptIndex]);
                const double ny = mapY(layer.points[ptIndex + 1]);
                ptIndex += 2;
                appendLine(segments, curX, curY, nx, ny);
                curX = nx;
                curY = ny;
            } else if (verb == VectorGlyph::Verb::Quad) {
                if (ptIndex + 4 > layer.points.size()) {
                    break;
                }
                const double cx = mapX(layer.points[ptIndex]);
                const double cy = mapY(layer.points[ptIndex + 1]);
                const double nx = mapX(layer.points[ptIndex + 2]);
                const double ny = mapY(layer.points[ptIndex + 3]);
                ptIndex += 4;
                flattenQuad(segments, curX, curY, cx, cy, nx, ny);
                curX = nx;
                curY = ny;
            } else if (verb == VectorGlyph::Verb::Cubic) {
                if (ptIndex + 6 > layer.points.size()) {
                    break;
                }
                const double c1x = mapX(layer.points[ptIndex]);
                const double c1y = mapY(layer.points[ptIndex + 1]);
                const double c2x = mapX(layer.points[ptIndex + 2]);
                const double c2y = mapY(layer.points[ptIndex + 3]);
                const double nx = mapX(layer.points[ptIndex + 4]);
                const double ny = mapY(layer.points[ptIndex + 5]);
                ptIndex += 6;
                flattenCubic(segments, curX, curY, c1x, c1y, c2x, c2y, nx, ny);
                curX = nx;
                curY = ny;
            } else {
                if (hasStart) {
                    appendLine(segments, curX, curY, startX, startY);
                    curX = startX;
                    curY = startY;
                }
            }
        }
        if (hasStart) {
            appendLine(segments, curX, curY, startX, startY);
        }

        const bool evenOdd = layer.fillRule == VectorGlyph::FillRule::EvenOdd;
        const uint8_t targetValue = layer.operation == VectorGlyph::Operation::Clear ? 0 : 1;

        for (size_t sy = 0; sy < subH; ++sy) {
            const double scanY = static_cast<double>(sy) + 0.5;
            crossings.clear();
            for (const Segment &seg : segments) {
                if ((seg.y0 <= scanY && seg.y1 > scanY) || (seg.y1 <= scanY && seg.y0 > scanY)) {
                    const double t = (scanY - seg.y0) / (seg.y1 - seg.y0);
                    const double ix = seg.x0 + t * (seg.x1 - seg.x0);
                    const int dir = seg.y1 > seg.y0 ? 1 : -1;
                    crossings.emplace_back(ix, dir);
                }
            }
            if (crossings.empty()) {
                continue;
            }
            std::sort(crossings.begin(), crossings.end(), [](const auto &a, const auto &b) {
                return a.first < b.first;
            });
            int winding = 0;
            for (size_t i = 0; i < crossings.size(); ++i) {
                winding += crossings[i].second;
                const bool inside = evenOdd ? ((i & 1u) == 0u) : (winding != 0);
                if (inside && i + 1 < crossings.size()) {
                    const double left = std::max(0.0, crossings[i].first);
                    const double right = std::min(static_cast<double>(subW), crossings[i + 1].first);
                    if (right > left) {
                        const auto xStart = static_cast<size_t>(std::max(0.0, std::ceil(left - 0.5)));
                        const auto xEnd = static_cast<size_t>(std::max(0.0, std::ceil(right - 0.5)));
                        const size_t clampedEnd = std::min(subW, xEnd);
                        for (size_t sx = xStart; sx < clampedEnd; ++sx) {
                            mask[sy * subW + sx] = targetValue;
                        }
                    }
                }
            }
        }
    }

    pixels.assign(width * height * 4, 0);
    for (size_t y = 0; y < height; ++y) {
        for (size_t x = 0; x < width; ++x) {
            uint32_t sum = 0;
            for (size_t dy = 0; dy < kSubsamples; ++dy) {
                const size_t sy = y * kSubsamples + dy;
                for (size_t dx = 0; dx < kSubsamples; ++dx) {
                    sum += mask[sy * subW + x * kSubsamples + dx];
                }
            }
            pixels[(y * width + x) * 4 + 3] = static_cast<uint8_t>((sum * 255u + 8u) / 16u);
        }
    }
    return true;
}

} // namespace

bool canRasterizeVectorGlyphs() {
    return true;
}

bool rasterizeVectorGlyph(
    const VectorGlyph &glyph,
    double originX,
    double originY,
    double scaleX,
    double scaleY,
    size_t width,
    size_t height,
    std::vector<uint8_t> &pixels
) {
    if (width == 0 || height == 0 || width > 16384 || height > 16384) {
        return false;
    }
    static_assert(
        static_cast<int>(VectorGlyph::Verb::Move) == 0 && static_cast<int>(VectorGlyph::Verb::Line) == 1 &&
        static_cast<int>(VectorGlyph::Verb::Quad) == 2 && static_cast<int>(VectorGlyph::Verb::Cubic) == 3
    );

    JNIEnv *env = android::currentJNIEnv();
    jclass bridge = android::graphicsBridgeClass();
    if (!env || !bridge) {
        return rasterizeSoftwareFallback(glyph, originX, originY, scaleX, scaleY, width, height, pixels);
    }

    jmethodID beginMethod = env->GetStaticMethodID(bridge, "beginPathRasterization", "(IIDDDD)V");
    jmethodID fillMethod = env->GetStaticMethodID(bridge, "fillPathLayer", "([B[FZZ)V");
    jmethodID finishMethod =
        env->GetStaticMethodID(bridge, "finishPathRasterization", "()Landroid/graphics/Bitmap;");
    if (!beginMethod || !fillMethod || !finishMethod) {
        android::clearJNIException(env);
        return false;
    }

    env->CallStaticVoidMethod(
        bridge,
        beginMethod,
        static_cast<jint>(width),
        static_cast<jint>(height),
        static_cast<jdouble>(originX),
        static_cast<jdouble>(originY),
        static_cast<jdouble>(scaleX),
        static_cast<jdouble>(scaleY)
    );
    android::clearJNIException(env);

    for (const auto &layer : glyph.layers) {
        jbyteArray verbs = env->NewByteArray(static_cast<jsize>(layer.verbs.size()));
        jfloatArray points = env->NewFloatArray(static_cast<jsize>(layer.points.size()));
        if (!verbs || !points) {
            if (verbs) {
                env->DeleteLocalRef(verbs);
            }
            if (points) {
                env->DeleteLocalRef(points);
            }
            return false;
        }
        if (!layer.verbs.empty()) {
            env->SetByteArrayRegion(
                verbs,
                0,
                static_cast<jsize>(layer.verbs.size()),
                reinterpret_cast<const jbyte *>(layer.verbs.data())
            );
        }
        if (!layer.points.empty()) {
            env->SetFloatArrayRegion(points, 0, static_cast<jsize>(layer.points.size()), layer.points.data());
        }
        env->CallStaticVoidMethod(
            bridge,
            fillMethod,
            verbs,
            points,
            layer.operation == VectorGlyph::Operation::Clear ? JNI_TRUE : JNI_FALSE,
            layer.fillRule == VectorGlyph::FillRule::EvenOdd ? JNI_TRUE : JNI_FALSE
        );
        env->DeleteLocalRef(points);
        env->DeleteLocalRef(verbs);
        android::clearJNIException(env);
    }

    jobject bitmap = env->CallStaticObjectMethod(bridge, finishMethod);
    android::clearJNIException(env);
    if (!bitmap) {
        return false;
    }

    bool succeeded = false;
    AndroidBitmapInfo info{};
    void *address = nullptr;
    if (AndroidBitmap_getInfo(env, bitmap, &info) == ANDROID_BITMAP_RESULT_SUCCESS &&
        info.format == ANDROID_BITMAP_FORMAT_A_8 && info.width >= width && info.height >= height &&
        AndroidBitmap_lockPixels(env, bitmap, &address) == ANDROID_BITMAP_RESULT_SUCCESS &&
        address != nullptr) {
        pixels.assign(width * height * 4, 0);
        const auto *srcBase = static_cast<const uint8_t *>(address);
        for (size_t row = 0; row < height; ++row) {
            const uint8_t *src = srcBase + row * info.stride;
            uint8_t *dst = pixels.data() + row * width * 4;
            for (size_t col = 0; col < width; ++col) {
                dst[col * 4 + 3] = src[col];
            }
        }
        AndroidBitmap_unlockPixels(env, bitmap);
        succeeded = true;
    }
    env->DeleteLocalRef(bitmap);
    return succeeded;
}

} // namespace uiui::detail
