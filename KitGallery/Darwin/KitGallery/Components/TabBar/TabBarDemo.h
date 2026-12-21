//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "KitGallery/Darwin/KitGallery/Gallery/Wallpaper/GalleryWallpaper.h"
#include "UiUi/Views/TabBar/TabBar.h"
#include <array>

namespace ipr {
class ImageContent;
}

class TabBarDemoScene : public uiui::View {
    public:
    static std::shared_ptr<TabBarDemoScene> create();

    std::shared_ptr<uiui::TabBar> tabBar() const {
        return tabBar_;
    }

    protected:
    void layoutSubviews() override;

    void traitCollectionDidChange(const uiui::TraitCollection &previous) override;

    private:
    void configure();

    void updateSelection();
    void updateCaption();
    std::shared_ptr<ipr::ImageContent> captionContent(size_t index, double width);

    std::shared_ptr<uiui::TabBar> tabBar_;
    std::shared_ptr<uiui::View> captionCard_;
    std::shared_ptr<uiui::View> caption_;
    std::shared_ptr<GalleryWallpaperView> wallpaper_;
    // One content object per caption: the renderer keys its rasterizer and atlas membership by
    // content identity, so a caption is laid out and rasterized once per width/style and reused.
    std::array<std::shared_ptr<ipr::ImageContent>, 3> captionContents_;
    double captionWidth_ = 0;
};
