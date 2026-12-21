//
//  Created by ktiays on 2026/9/20.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/TabBar/TabBarDemo.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Drawing/GalleryCanvas.h"
#include "Scene/ImageContent.h"
#include "UiUi/Images/Image.h"
#include "UiUi/Text/StringLayout/StringLayout.h"
#include <algorithm>
#include <cmath>
#include <string>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace {
// The symbol above the title; the title alone, centered, without system resources.
std::shared_ptr<ipr::LayerContent>
tabContent(const char *title, const char *symbolName, bool selected = false) {
    const auto symbol = uiui::Image::systemNamed(
        symbolName,
        uiui::ImageSymbolConfiguration::withPointSize(
            18, uiui::ImageSymbolWeight::Medium, uiui::ImageSymbolScale::Large
        )
    );
    const auto icon = symbol ? symbol->withTintColor({1, 1, 1, 1}) : nullptr;
    const std::string text = title;
    return makeGalleryImageContent({94, 54}, [&](GalleryCanvas &canvas) {
        if (icon) {
            const auto drawn = icon->size();
            canvas.drawImage(
                icon,
                {std::round((94 - drawn.width) * 1.5) / 3,
                 std::round((20 - drawn.height / 2) * 3) / 3,
                 drawn.width,
                 drawn.height}
            );
        }
        uiui::ParagraphStyle paragraph;
        paragraph.alignment = uiui::TextAlignment::Center;
        uiui::TextAttributes style;
        style.font =
            uiui::Font::systemFont(10, selected ? uiui::FontWeight::Semibold : uiui::FontWeight::Medium);
        style.foregroundColor = uiui::Color::white();
        style.paragraphStyle = paragraph;
        const uiui::AttributedString attributed(text, style);
        const auto measured = uiui::StringLayout::create(attributed, {});
        const double width = measured ? std::ceil(measured->size().width * 3) / 3 : 94;
        const auto layout = uiui::StringLayout::create(attributed, {}, {{width, 12}});
        if (const auto image = layout ? layout->image({width, 12}, 3) : nullptr) {
            canvas.drawImage(image, {std::round((94 - width) * 1.5) / 3, icon ? 35.0 : 18.0, width, 12});
        }
    });
}

GalleryWallpaper wallpaperForTab(size_t index) {
    switch (index) {
        case 0:
            return GalleryWallpaper::Waves;
        case 1:
            return GalleryWallpaper::CirclesBlue;
        default:
            return GalleryWallpaper::CirclesPink;
    }
}
} // namespace

std::shared_ptr<TabBarDemoScene> TabBarDemoScene::create() {
    auto result = std::make_shared<TabBarDemoScene>();
    result->configure();
    return result;
}

void TabBarDemoScene::configure() {
    setBackgroundColor(uiui::Color::systemBackground());
    wallpaper_ = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::Waves);
    wallpaper_->setUserInteractionEnabled(false);
    addSubview(wallpaper_);
    captionCard_ = std::make_shared<uiui::View>();
    captionCard_->setUserInteractionEnabled(false);
    captionCard_->setBackgroundColor(uiui::Color::secondarySystemBackground().withAlphaComponent(0.82f));
    captionCard_->layer()->setCornerRadius(20);
    captionCard_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    addSubview(captionCard_);
    caption_ = std::make_shared<uiui::View>();
    caption_->setUserInteractionEnabled(false);
    captionCard_->addSubview(caption_);
    tabBar_ = std::make_shared<uiui::TabBar>();
    tabBar_->setItems(
        {{"home", "Home", tabContent("Home", "house.fill"), true, tabContent("Home", "house.fill", true)},
         {"search",
          "Search",
          tabContent("Search", "magnifyingglass"),
          true,
          tabContent("Search", "magnifyingglass", true)},
         {"profile",
          "Profile",
          tabContent("Profile", "person.crop.circle"),
          true,
          tabContent("Profile", "person.crop.circle", true)}}
    );
    addSubview(tabBar_);
    std::weak_ptr<TabBarDemoScene> weak = std::static_pointer_cast<TabBarDemoScene>(shared_from_this());
    tabBar_->setSelectionChanged([weak](auto, size_t) {
        if (auto scene = weak.lock()) {
            scene->updateSelection();
        }
    });
    updateSelection();
}

void TabBarDemoScene::traitCollectionDidChange(const uiui::TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (previous.userInterfaceStyle != traitCollection().userInterfaceStyle) {
        captionContents_.fill(nullptr);
        updateCaption();
    }
}

void TabBarDemoScene::updateSelection() {
    const size_t index = std::min<size_t>(tabBar_->selectedIndex().value_or(0), captionContents_.size() - 1);
    wallpaper_->setWallpaper(wallpaperForTab(index));
    updateCaption();
}

void TabBarDemoScene::updateCaption() {
    const double safeWidth =
        std::max(0.0, bounds().size.width - safeAreaInsets().left - safeAreaInsets().right);
    const double cardWidth = std::max(48.0, std::min(520.0, safeWidth - 48));
    const double width = std::max(1.0, cardWidth - 40);
    if (width != captionWidth_) {
        captionWidth_ = width;
        captionContents_.fill(nullptr);
    }
    const size_t index = std::min<size_t>(tabBar_->selectedIndex().value_or(0), captionContents_.size() - 1);
    // `Layer::setContent` ignores an unchanged content, so repeated calls with the cached object
    // neither re-rasterize nor invalidate the renderer's atlas slot.
    caption_->layer()->setContent(captionContent(index, width));
}

std::shared_ptr<ipr::ImageContent> TabBarDemoScene::captionContent(size_t index, double width) {
    if (captionContents_[index]) {
        return captionContents_[index];
    }
    const auto selected = std::array{"Home", "Search", "Profile"}[index];
    const auto &traits = traitCollection();
    const uiui::Color primary(uiui::Color::label().resolvedColor(traits));
    const uiui::Color secondary(uiui::Color::secondaryLabel().resolvedColor(traits));
    uiui::ParagraphStyle paragraph;
    paragraph.paragraphSpacing = 6;
    const auto style = [&](double size, uiui::FontWeight weight, uiui::Color color) {
        uiui::TextAttributes attributes;
        attributes.font = uiui::Font::systemFont(size, weight);
        attributes.foregroundColor = color;
        attributes.paragraphStyle = paragraph;
        return attributes;
    };
    uiui::AttributedString text("Tab Bar\n", style(28, uiui::FontWeight::Bold, primary));
    text.append(std::string("Selected: ") + selected + "\n", style(15, uiui::FontWeight::Semibold, primary));
    text.append(
        "Tap a tab, or hold and slide across the Liquid Glass lens. Switching tabs cycles iPadOS "
        "wallpapers.",
        style(13, uiui::FontWeight::Regular, secondary)
    );
    const ipr::Size size{width, 126};
    const auto layout = uiui::StringLayout::create(text, {}, {{size.width, size.height}});
    const auto image = layout ? layout->image(size, 3) : nullptr;
    captionContents_[index] = image ? image->makeContent() : nullptr;
    return captionContents_[index];
}

void TabBarDemoScene::layoutSubviews() {
    const auto size = bounds().size;
    wallpaper_->setFrame(bounds());
    // Below a navigation bar when the scene fills a page, and beside a split view's sidebar.
    const auto safe = safeAreaInsets();
    const double top = safe.top;
    const double safeWidth = std::max(0.0, size.width - safe.left - safe.right);
    const double cardWidth = std::max(48.0, std::min(520.0, safeWidth - 48));
    captionCard_->setFrame({safe.left + 24, top + 20, cardWidth, 158});
    caption_->setFrame({20, 18, std::max(1.0, cardWidth - 40), 126});
    updateCaption();
#if (defined(TARGET_OS_IOS) && TARGET_OS_IOS) || defined(__EMSCRIPTEN__)
    // The browser gallery is the iOS gallery. A phone's bar spans the bottom edge, its height including
    // the bottom safe area; elsewhere its platter is centered in the safe area, above its bottom.
    const auto fitted = tabBar_->sizeThatFits(size);
    const bool phone = traitCollection().userInterfaceIdiom == uiui::UserInterfaceIdiom::Phone;
    tabBar_->setFrame(
        {phone ? 0 : safe.left + (safeWidth - fitted.width) / 2,
         size.height - fitted.height - (phone ? 0 : safe.bottom),
         fitted.width,
         fitted.height}
    );
#else
    const double width = std::min(274.0, std::max(24.0, size.width - 40));
    tabBar_->setFrame({(size.width - width) / 2, std::max(top + 190, size.height - 125), width, 62});
#endif
}
