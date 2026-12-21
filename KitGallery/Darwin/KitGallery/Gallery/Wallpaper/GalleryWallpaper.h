//
//  Created by ktiays on 2026/11/13.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Resources/ResourceBundle.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include <memory>
#include <optional>
#include <string_view>

enum class GalleryWallpaper {
    Waves,
    CirclesBlue,
    CirclesPink,
    MiniPurple,
};

// KitGallery.resources, shipped alongside the gallery application.
std::shared_ptr<const uiui::ResourceBundle> galleryResourceBundle();

std::string_view galleryWallpaperTitle(GalleryWallpaper wallpaper);

// Displays one of the official iPadOS Light/Dark wallpaper pairs, switching images automatically
// when the view's userInterfaceStyle trait changes.
class GalleryWallpaperView : public uiui::ImageView {
    public:
    explicit GalleryWallpaperView(GalleryWallpaper wallpaper = GalleryWallpaper::Waves);

    GalleryWallpaper wallpaper() const {
        return wallpaper_;
    }

    void setWallpaper(GalleryWallpaper wallpaper);

    protected:
    void layoutSubviews() override;

    void didMoveToWindow() override;

    void traitCollectionDidChange(const uiui::TraitCollection &previous) override;

    private:
    void ensureConfigured();

    void configureFallbackBackground();

    void updateAppearanceImage();

    bool configured_ = false;
    // Whether the background is the wallpaper's fallback color, which a client's own background replaces.
    bool showsFallbackBackground_ = false;
    GalleryWallpaper wallpaper_ = GalleryWallpaper::Waves;
    std::optional<bool> loadedDark_;
};
