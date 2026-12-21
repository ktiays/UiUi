//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Gallery/Wallpaper/GalleryWallpaper.h"
#include <mutex>

namespace {
constexpr const char *galleryResourcesName = "KitGallery.resources";

struct WallpaperNames {
    std::string_view title;
    std::string_view light;
    std::string_view dark;
    uiui::Color lightFallback;
    uiui::Color darkFallback;
};

WallpaperNames namesForWallpaper(GalleryWallpaper wallpaper) {
    switch (wallpaper) {
        case GalleryWallpaper::Waves:
            return {
                "iPadOS Waves",
                "Wallpapers/WavesLight",
                "Wallpapers/WavesDark",
                uiui::Color(0.18f, 0.56f, 0.68f, 1.0f),
                uiui::Color(0.06f, 0.16f, 0.28f, 1.0f),
            };
        case GalleryWallpaper::CirclesBlue:
            return {
                "Circles Blue",
                "Wallpapers/CirclesBlueLight",
                "Wallpapers/CirclesBlueDark",
                uiui::Color(0.76f, 0.88f, 0.99f, 1.0f),
                uiui::Color(0.03f, 0.06f, 0.26f, 1.0f),
            };
        case GalleryWallpaper::CirclesPink:
            return {
                "Circles Pink",
                "Wallpapers/CirclesPinkLight",
                "Wallpapers/CirclesPinkDark",
                uiui::Color(0.96f, 0.78f, 0.86f, 1.0f),
                uiui::Color(0.24f, 0.05f, 0.16f, 1.0f),
            };
        case GalleryWallpaper::MiniPurple:
            return {
                "iPad mini",
                "Wallpapers/MiniPurpleLight",
                "Wallpapers/MiniPurpleDark",
                uiui::Color(0.32f, 0.16f, 0.42f, 1.0f),
                uiui::Color(0.12f, 0.06f, 0.22f, 1.0f),
            };
    }
    return namesForWallpaper(GalleryWallpaper::Waves);
}
} // namespace

std::shared_ptr<const uiui::ResourceBundle> galleryResourceBundle() {
    static std::once_flag once;
    static std::shared_ptr<const uiui::ResourceBundle> bundle;
    std::call_once(once, [] { bundle = uiui::ResourceBundle::fromResourceNamed(galleryResourcesName); });
    return bundle;
}

std::string_view galleryWallpaperTitle(GalleryWallpaper wallpaper) {
    return namesForWallpaper(wallpaper).title;
}

// The wallpaper fills its bounds unless a client asks otherwise: the defaults are set here, before a client's
// setters (the Image View page's samples set their own gravity and background), not when the view is first
// laid out.
GalleryWallpaperView::GalleryWallpaperView(GalleryWallpaper wallpaper) : wallpaper_(wallpaper) {
    // The layer's gravity directly: the view has no image to update yet.
    layer()->setContentGravity(ipr::ContentGravity::ResizeAspectFill);
    setClipsToBounds(true);
}

void GalleryWallpaperView::setWallpaper(GalleryWallpaper wallpaper) {
    if (wallpaper_ == wallpaper) {
        ensureConfigured();
        return;
    }
    wallpaper_ = wallpaper;
    loadedDark_.reset();
    if (!configured_) {
        ensureConfigured();
        return;
    }
    configureFallbackBackground();
    updateAppearanceImage();
}

void GalleryWallpaperView::layoutSubviews() {
    ensureConfigured();
    ImageView::layoutSubviews();
}

void GalleryWallpaperView::didMoveToWindow() {
    ImageView::didMoveToWindow();
    ensureConfigured();
    updateAppearanceImage();
}

void GalleryWallpaperView::traitCollectionDidChange(const uiui::TraitCollection &previous) {
    ImageView::traitCollectionDidChange(previous);
    ensureConfigured();
    if (previous.userInterfaceStyle != traitCollection().userInterfaceStyle) {
        updateAppearanceImage();
    }
}

void GalleryWallpaperView::ensureConfigured() {
    if (configured_ || weak_from_this().expired()) {
        return;
    }
    configured_ = true;
    configureFallbackBackground();
    updateAppearanceImage();
}

void GalleryWallpaperView::configureFallbackBackground() {
    const auto names = namesForWallpaper(wallpaper_);
    // A background the client set is kept; otherwise the fallback shows while the image is missing.
    const auto &current = backgroundColor();
    if (showsFallbackBackground_ || (!current.isDynamic() && current.components().alpha == 0)) {
        showsFallbackBackground_ = true;
        setBackgroundColor(uiui::Color::dynamic([names](const uiui::TraitCollection &traits) {
            return traits.userInterfaceStyle == uiui::UserInterfaceStyle::Dark ? names.darkFallback
                                                                               : names.lightFallback;
        }));
    }
}

void GalleryWallpaperView::updateAppearanceImage() {
    const bool dark = traitCollection().userInterfaceStyle == uiui::UserInterfaceStyle::Dark;
    if (loadedDark_ == dark) {
        return;
    }
    loadedDark_ = dark;
    std::shared_ptr<const uiui::Image> selected;
    if (const auto bundle = galleryResourceBundle()) {
        const auto names = namesForWallpaper(wallpaper_);
        selected = uiui::Image::named(dark ? names.dark : names.light, *bundle);
        if (!selected) {
            selected = uiui::Image::named(dark ? names.light : names.dark, *bundle);
        }
    }
    if (image() != selected) {
        setImage(std::move(selected));
    }
}
