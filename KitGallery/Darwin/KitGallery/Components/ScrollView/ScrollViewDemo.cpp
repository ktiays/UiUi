//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/ScrollView/ScrollViewDemo.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Text/GalleryLabel.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Wallpaper/GalleryWallpaper.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include <algorithm>
#include <array>
#include <string>

namespace {
class ScrollViewDemo final : public uiui::View {
    public:
    void configure() {
        scroll_ = std::make_shared<uiui::ScrollView>();
        scroll_->setBackgroundColor(uiui::Color::secondarySystemBackground());
        scroll_->layer()->setCornerRadius(16);
        scroll_->setAlwaysBounceVertical(true);
        scroll_->setDirectionalLockEnabled(true);
        addSubview(scroll_);
        pages_ = std::make_shared<uiui::ScrollView>();
        pages_->setPagingEnabled(true);
        pages_->setDirectionalLockEnabled(true);
        scroll_->addSubview(pages_);
        constexpr std::array<GalleryWallpaper, 3> wallpapers = {
            GalleryWallpaper::Waves,
            GalleryWallpaper::CirclesBlue,
            GalleryWallpaper::CirclesPink,
        };
        for (unsigned i = 0; i < 3; ++i) {
            auto page = std::make_shared<GalleryWallpaperView>(wallpapers[i]);
            page->layer()->setCornerRadius(14);
            page->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
            auto badge = std::make_shared<uiui::View>();
            badge->setBackgroundColor(uiui::Color::black().withAlphaComponent(0.36f));
            badge->layer()->setCornerRadius(16);
            badge->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
            auto title = makeGalleryLabel(
                "Page " + std::to_string(i + 1) + " · " + std::string(galleryWallpaperTitle(wallpapers[i])),
                17,
                true
            );
            title->setTextColor(uiui::Color::white());
            badge->setFrame({16, 16, 260, 32});
            title->setFrame({12, 4, 236, 24});
            badge->addSubview(title);
            page->addSubview(badge);
            pages_->addSubview(page);
        }
        for (unsigned i = 0; i < 18; ++i) {
            auto row = std::make_shared<uiui::View>();
            row->setBackgroundColor(uiui::Color::tertiarySystemBackground());
            row->layer()->setCornerRadius(10);
            auto title = makeGalleryLabel("Scroll item " + std::to_string(i + 1), 17);
            title->setFrame({18, 20, 240, 24});
            row->addSubview(title);
            scroll_->addSubview(row);
            rows_.push_back(row);
        }
    }

    protected:
    void layoutSubviews() override {
        const double width = std::max(0.0, bounds().size.width - 32);
        scroll_->setFrame({16, 16, width, std::max(0.0, bounds().size.height - 32)});
        const double pageWidth = std::max(0.0, width - 24);
        pages_->setFrame({12, 12, pageWidth, 146});
        pages_->setContentSize({3 * pageWidth, 146});
        const auto pages = pages_->subviews();
        for (size_t i = 0; i < pages.size(); ++i) {
            pages[i]->setFrame({i * pageWidth + 4, 0, std::max(0.0, pageWidth - 8), 142});
        }
        for (size_t i = 0; i < rows_.size(); ++i) {
            rows_[i]->setFrame({16, 174 + i * 80.0, std::max(0.0, width - 32), 68});
        }
        scroll_->setContentSize({width, 174 + rows_.size() * 80.0});
    }

    private:
    std::shared_ptr<uiui::ScrollView> scroll_;
    std::shared_ptr<uiui::ScrollView> pages_;
    std::vector<std::shared_ptr<uiui::View>> rows_;
};
} // namespace

std::shared_ptr<uiui::View> makeScrollViewDemo() {
    auto view = std::make_shared<ScrollViewDemo>();
    view->configure();
    return view;
}
