//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/ContextMenu/ContextMenuDemo.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Text/GalleryLabel.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Wallpaper/GalleryWallpaper.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Images/Image.h"
#include "UiUi/Menus/Action/Action.h"
#include "UiUi/Menus/ContextMenuConfiguration/ContextMenuConfiguration.h"
#include "UiUi/Menus/ContextMenuInteraction/ContextMenuInteraction.h"
#include "UiUi/Menus/DeferredMenuElement/DeferredMenuElement.h"
#include "UiUi/Menus/Menu/Menu.h"
#include "UiUi/Views/Button/Button.h"
#include "UiUi/Views/CollectionView/CollectionView.h"
#include "UiUi/Views/CollectionView/CollectionViewCell.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionViewCompositionalLayout.h"
#include "UiUi/Views/CollectionViewDiffableDataSource/CollectionViewDiffableDataSource.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "UiUi/Views/Label/Label.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace {

using namespace uiui;

constexpr double outerMargin = 20;
constexpr double cardGap = 12;
constexpr double sectionGap = 24;
constexpr double headerHeight = 22;
constexpr double deferredDelaySeconds = 0.55;

std::string appearanceLabel(ContextMenuInteractionAppearance appearance) {
    switch (appearance) {
        case ContextMenuInteractionAppearance::Rich:
            return "Rich";
        case ContextMenuInteractionAppearance::Compact:
            return "Compact";
        case ContextMenuInteractionAppearance::Unknown:
            return "Unknown";
    }
    return "Unknown";
}

std::shared_ptr<View> makeRoundedCard(Color color, double radius = 18) {
    auto view = std::make_shared<View>();
    view->setBackgroundColor(color);
    view->layer()->setCornerRadius(radius);
    view->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    view->setClipsToBounds(true);
    return view;
}

std::shared_ptr<ImageView> makeSymbolIcon(const char *name, Color tint, double pointSize = 18) {
    auto image = Image::systemNamed(
        name,
        ImageSymbolConfiguration::withPointSize(
            pointSize, ImageSymbolWeight::Semibold, ImageSymbolScale::Medium
        )
    );
    auto icon = std::make_shared<ImageView>(
        image ? image->withRenderingMode(ImageRenderingMode::AlwaysTemplate) : nullptr
    );
    icon->setContentGravity(ipr::ContentGravity::Center);
    icon->setTintColor(tint);
    icon->setUserInteractionEnabled(false);
    return icon;
}

// Generic closure-backed ContextMenuInteractionDelegate so each showcase target provides its own menu.
class ClosureMenuDelegate final : public ContextMenuInteractionDelegate {
    public:
    using ConfigurationBuilder =
        std::function<std::shared_ptr<ContextMenuConfiguration>(ContextMenuInteraction &, ipr::Point)>;
    using LifecycleCallback = std::function<void(ContextMenuInteraction &, const ContextMenuConfiguration &)>;

    ClosureMenuDelegate(
        ConfigurationBuilder builder,
        LifecycleCallback onDisplay = {},
        LifecycleCallback onEnd = {},
        LifecycleCallback onPreviewAction = {}
    )
        : builder_(std::move(builder)), onDisplay_(std::move(onDisplay)), onEnd_(std::move(onEnd)),
          onPreviewAction_(std::move(onPreviewAction)) {}

    std::shared_ptr<ContextMenuConfiguration>
    configurationForMenuAtLocation(ContextMenuInteraction &interaction, ipr::Point location) override {
        return builder_ ? builder_(interaction, location) : nullptr;
    }

    void willDisplayMenu(
        ContextMenuInteraction &interaction, const ContextMenuConfiguration &configuration
    ) override {
        if (onDisplay_) {
            onDisplay_(interaction, configuration);
        }
    }

    void
    willEnd(ContextMenuInteraction &interaction, const ContextMenuConfiguration &configuration) override {
        if (onEnd_) {
            onEnd_(interaction, configuration);
        }
    }

    void willPerformPreviewActionForMenu(
        ContextMenuInteraction &interaction, const ContextMenuConfiguration &configuration
    ) override {
        if (onPreviewAction_) {
            onPreviewAction_(interaction, configuration);
        }
    }

    private:
    ConfigurationBuilder builder_;
    LifecycleCallback onDisplay_;
    LifecycleCallback onEnd_;
    LifecycleCallback onPreviewAction_;
};

// A compact card showing an icon badge, title, subtitle and live state summary.
class ShowcaseCard final : public View {
    public:
    static std::shared_ptr<ShowcaseCard> create(
        const char *symbolName, Color accent, std::string title, std::string subtitle, std::string status = {}
    ) {
        auto card = std::make_shared<ShowcaseCard>();
        card->setBackgroundColor(Color::secondarySystemBackground());
        card->layer()->setCornerRadius(18);
        card->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        card->setClipsToBounds(true);

        card->iconBadge_ = makeRoundedCard(accent.withAlphaComponent(0.16f), 10);
        card->iconBadge_->setUserInteractionEnabled(false);
        card->icon_ = makeSymbolIcon(symbolName, accent);
        card->iconBadge_->addSubview(card->icon_);
        card->addSubview(card->iconBadge_);

        card->title_ = makeGalleryLabel(std::move(title), 15, true, 2);
        card->title_->setUserInteractionEnabled(false);
        card->addSubview(card->title_);

        card->subtitle_ = makeGalleryLabel(std::move(subtitle), 12, false, 2);
        card->subtitle_->setTextColor(Color::secondaryLabel());
        card->subtitle_->setUserInteractionEnabled(false);
        card->addSubview(card->subtitle_);

        card->status_ = makeGalleryLabel(std::move(status), 12, true, 2);
        card->status_->setTextColor(accent);
        card->status_->setUserInteractionEnabled(false);
        card->addSubview(card->status_);
        return card;
    }

    void setStatus(std::string text) {
        status_->setText(std::move(text));
        setNeedsLayout();
    }

    protected:
    void layoutSubviews() override {
        View::layoutSubviews();
        const auto size = bounds().size;
        constexpr double inset = 14;
        const double innerWidth = std::max(0.0, size.width - inset * 2);
        iconBadge_->setFrame({inset, inset, 34, 34});
        icon_->setFrame({0, 0, 34, 34});
        const double titleY = inset + 42;
        const auto titleHeight =
            std::min(38.0, std::max(19.0, title_->sizeThatFits({innerWidth, 40}).height));
        title_->setFrame({inset, titleY, innerWidth, titleHeight});
        const double subtitleY = titleY + titleHeight + 4;
        const auto subtitleHeight =
            std::min(32.0, std::max(16.0, subtitle_->sizeThatFits({innerWidth, 34}).height));
        subtitle_->setFrame({inset, subtitleY, innerWidth, subtitleHeight});
        const double statusY = std::max(subtitleY + subtitleHeight + 6, size.height - inset - 28);
        status_->setFrame({inset, statusY, innerWidth, std::max(0.0, size.height - inset - statusY)});
    }

    private:
    std::shared_ptr<View> iconBadge_;
    std::shared_ptr<ImageView> icon_;
    std::shared_ptr<Label> title_;
    std::shared_ptr<Label> subtitle_;
    std::shared_ptr<Label> status_;
};

// Photo grid data & cell for CollectionView context menu demonstration.
struct PhotoItem {
    int id = 0;
    std::string title;
    GalleryWallpaper wallpaper = GalleryWallpaper::Waves;
    bool favorited = false;
};

enum class PhotoGridSection { Main };

class PhotoGridCell final : public CollectionViewCell {
    public:
    void configure(const PhotoItem &item) {
        if (!wallpaper_) {
            setUp();
        }
        wallpaper_->setWallpaper(item.wallpaper);
        title_->setText(item.title);
        heart_->setHidden(!item.favorited);
        setNeedsLayout();
    }

    void updateConfiguration(const CellConfigurationState &state) override {
        CollectionViewCell::updateConfiguration(state);
        if (selectionOverlay_) {
            selectionOverlay_->setHidden(!state.isSelected);
        }
        if (checkBadge_) {
            checkBadge_->setHidden(!state.isSelected);
        }
    }

    protected:
    void layoutSubviews() override {
        CollectionViewCell::layoutSubviews();
        const auto size = bounds().size;
        if (!wallpaper_) {
            return;
        }
        wallpaper_->setFrame({0, 0, size.width, size.height});
        selectionOverlay_->setFrame({0, 0, size.width, size.height});
        const double badgeWidth =
            std::min(size.width - 16, title_->sizeThatFits({size.width - 32, 20}).width + 18);
        titlePill_->setFrame({8, size.height - 32, std::max(0.0, badgeWidth), 24});
        title_->setFrame({9, 3, std::max(0.0, badgeWidth - 18), 18});
        heart_->setFrame({8, 8, 24, 24});
        heartIcon_->setFrame({0, 0, 24, 24});
        checkBadge_->setFrame({size.width - 32, 8, 24, 24});
        checkIcon_->setFrame({0, 0, 24, 24});
    }

    private:
    void setUp() {
        layer()->setCornerRadius(16);
        layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        setClipsToBounds(true);

        auto content = contentView();
        content->setClipsToBounds(true);
        wallpaper_ = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::Waves);
        wallpaper_->setUserInteractionEnabled(false);
        content->addSubview(wallpaper_);

        selectionOverlay_ = std::make_shared<View>();
        selectionOverlay_->setBackgroundColor(Color::systemBlue().withAlphaComponent(0.28f));
        selectionOverlay_->setUserInteractionEnabled(false);
        selectionOverlay_->setHidden(true);
        content->addSubview(selectionOverlay_);

        titlePill_ = makeRoundedCard(Color::black().withAlphaComponent(0.46f), 12);
        titlePill_->setUserInteractionEnabled(false);
        title_ = makeGalleryLabel({}, 12, true);
        title_->setTextColor(Color::white());
        title_->setUserInteractionEnabled(false);
        titlePill_->addSubview(title_);
        content->addSubview(titlePill_);

        heart_ = makeRoundedCard(Color::black().withAlphaComponent(0.42f), 12);
        heart_->setUserInteractionEnabled(false);
        heart_->setHidden(true);
        heartIcon_ = makeSymbolIcon("heart.fill", Color::systemPink(), 12);
        heart_->addSubview(heartIcon_);
        content->addSubview(heart_);

        checkBadge_ = makeRoundedCard(Color::systemBlue(), 12);
        checkBadge_->setUserInteractionEnabled(false);
        checkBadge_->setHidden(true);
        checkIcon_ = makeSymbolIcon("checkmark", Color::white(), 12);
        checkBadge_->addSubview(checkIcon_);
        content->addSubview(checkBadge_);
    }

    std::shared_ptr<GalleryWallpaperView> wallpaper_;
    std::shared_ptr<View> selectionOverlay_;
    std::shared_ptr<View> titlePill_;
    std::shared_ptr<Label> title_;
    std::shared_ptr<View> heart_;
    std::shared_ptr<ImageView> heartIcon_;
    std::shared_ptr<View> checkBadge_;
    std::shared_ptr<ImageView> checkIcon_;
};

class ContextMenuDemoView final : public ScrollView, public CollectionViewDelegate {
    public:
    using PhotoDataSource = CollectionViewDiffableDataSource<PhotoGridSection, int>;

    static std::shared_ptr<ContextMenuDemoView> create() {
        auto view = std::make_shared<ContextMenuDemoView>();
        view->build(view);
        return view;
    }

    ~ContextMenuDemoView() override {
        invalidateDeferredTimers();
    }

    bool implementsContextMenuConfiguration() const override {
        return true;
    }

    std::shared_ptr<ContextMenuConfiguration> contextMenuConfigurationForItemsAtIndexPaths(
        CollectionView &collectionView, const std::vector<IndexPath> &indexPaths, ipr::Point
    ) override {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuDemoView>(shared_from_this()));
        if (indexPaths.empty()) {
            return ContextMenuConfiguration::create(
                "contextmenu.collection.background", [weak](const auto &) {
                    auto add = Action::create("Add Photo", Image::systemNamed("plus"), {}, [weak](Action &) {
                        if (const auto self = weak.lock()) {
                            self->addPhotoItem();
                        }
                    });
                    auto selectAll =
                        Action::create("Select All", Image::systemNamed("checkmark"), {}, [weak](Action &) {
                            if (const auto self = weak.lock()) {
                                self->selectAllPhotos();
                            }
                        });
                    auto reset = Action::create(
                        "Reset Grid", Image::systemNamed("arrow.up.arrow.down"), {}, [weak](Action &) {
                            if (const auto self = weak.lock()) {
                                self->resetPhotoGrid();
                            }
                        }
                    );
                    return Menu::create("Photo Grid", {add, selectAll, reset});
                }
            );
        }

        std::vector<int> ids;
        for (const auto &path : indexPaths) {
            if (const auto id = photoDataSource_->itemIdentifierForIndexPath(path)) {
                ids.push_back(*id);
            }
        }
        if (ids.empty()) {
            return nullptr;
        }
        const bool single = ids.size() == 1;
        const PhotoItem *firstItem = findPhoto(ids.front());
        std::string menuTitle =
            single && firstItem ? firstItem->title : std::to_string(ids.size()) + " Selected Photos";
        const bool allFavorited = std::all_of(ids.begin(), ids.end(), [&](int id) {
            const auto *item = findPhoto(id);
            return item && item->favorited;
        });

        return ContextMenuConfiguration::create(
            "contextmenu.collection.items",
            [weak, ids, menuTitle = std::move(menuTitle), allFavorited](const auto &) {
                auto favorite = Action::create(
                    allFavorited ? "Unfavorite" : "Favorite",
                    Image::systemNamed(allFavorited ? "heart.fill" : "heart"),
                    {},
                    [weak, ids, target = !allFavorited](Action &) {
                        if (const auto self = weak.lock()) {
                            self->setPhotosFavorited(ids, target);
                        }
                    }
                );
                auto duplicate = Action::create(
                    "Duplicate", Image::systemNamed("plus.square.on.square"), {}, [weak, ids](Action &) {
                        if (const auto self = weak.lock()) {
                            self->duplicatePhotos(ids);
                        }
                    }
                );
                auto clear =
                    Action::create("Clear Selection", Image::systemNamed("minus"), {}, [weak](Action &) {
                        if (const auto self = weak.lock()) {
                            self->clearPhotoSelection();
                        }
                    });
                auto remove = Action::create(
                    ids.size() == 1 ? "Remove" : "Remove " + std::to_string(ids.size()) + " Photos",
                    Image::systemNamed("trash"),
                    {},
                    [weak, ids](Action &) {
                        if (const auto self = weak.lock()) {
                            self->removePhotos(ids);
                        }
                    }
                );
                remove->setAttributes(MenuElementAttributes::Destructive);

                auto compact =
                    Menu::create({}, nullptr, {}, MenuOptions::DisplayInline, {favorite, duplicate});
                compact->setPreferredElementSize(MenuElementSize::Medium);
                return Menu::create(
                    menuTitle,
                    {compact, Menu::create({}, nullptr, {}, MenuOptions::DisplayInline, {clear, remove})}
                );
            }
        );
    }

    void willDisplayContextMenu(CollectionView &, const ContextMenuConfiguration &configuration) override {
        setStatus("Presenting " + configuration.identifier() + " (Collection View).");
    }

    void willEndContextMenuInteraction(CollectionView &, const ContextMenuConfiguration &) override {
        updateCollectionHeader();
    }

    void willPerformPreviewActionForMenuWithConfiguration(
        CollectionView &, const ContextMenuConfiguration &configuration
    ) override {
        setStatus("Opened preview from Collection View (" + configuration.identifier() + ").");
    }

    void didSelectItemAtIndexPath(CollectionView &, const IndexPath &) override {
        updateCollectionHeader();
    }

    void didDeselectItemAtIndexPath(CollectionView &, const IndexPath &) override {
        updateCollectionHeader();
    }

    protected:
    void layoutSubviews() override {
        ScrollView::layoutSubviews();
        const auto size = bounds().size;
        const auto safe = safeAreaInsets();
        const double left = outerMargin + safe.left;
        const double width = std::max(0.0, size.width - left - outerMargin - safe.right);
        double y = 16;

        // Top live feedback banner.
        const double statusTextWidth = std::max(0.0, width - 32);
        const double statusTextHeight =
            std::max(18.0, statusText_->sizeThatFits({statusTextWidth, 60}).height);
        const double statusCardHeight = 14 + 18 + 4 + statusTextHeight + 14;
        statusCard_->setFrame({left, y, width, statusCardHeight});
        statusHeading_->setFrame({16, 14, statusTextWidth, 18});
        statusText_->setFrame({16, 36, statusTextWidth, statusTextHeight});
        y += statusCardHeight + sectionGap;

        const auto placeHeader = [&](const std::shared_ptr<Label> &label) {
            label->setFrame({left, y, width, headerHeight});
            y += headerHeight + 8;
        };

        const auto placeTwoCards =
            [&](const std::shared_ptr<View> &first, const std::shared_ptr<View> &second, double height) {
                if (width >= 320) {
                    const double columnWidth = (width - cardGap) / 2;
                    first->setFrame({left, y, columnWidth, height});
                    second->setFrame({left + columnWidth + cardGap, y, columnWidth, height});
                    y += height + sectionGap;
                } else {
                    first->setFrame({left, y, width, height});
                    y += height + cardGap;
                    second->setFrame({left, y, width, height});
                    y += height + sectionGap;
                }
            };

        // 1. Rich preview & standard menu hero card.
        placeHeader(heroHeader_);
        constexpr double heroHeight = 176;
        heroCard_->setFrame({left, y, width, heroHeight});
        heroWallpaper_->setFrame({0, 0, width, heroHeight});
        heroScrim_->setFrame({0, heroHeight - 76, width, 76});
        heroTitle_->setFrame({16, heroHeight - 62, std::max(0.0, width - 32), 24});
        heroSubtitle_->setFrame({16, heroHeight - 36, std::max(0.0, width - 32), 20});
        const double pillWidth =
            std::min(std::max(0.0, width - 32), heroPillLabel_->sizeThatFits({width, 20}).width + 24);
        heroPill_->setFrame({14, 14, pillWidth, 28});
        heroPillLabel_->setFrame({12, 4, std::max(0.0, pillWidth - 24), 20});
        y += heroHeight + sectionGap;

        // 2. Element layouts (Palette + Small row, and KeepsMenuPresented + States).
        placeHeader(layoutsHeader_);
        placeTwoCards(paletteCard_, liveCard_, 162);

        // 3. Stacked submenus & single selection.
        placeHeader(submenusHeader_);
        constexpr double submenuCardHeight = 148;
        submenuCard_->setFrame({left, y, width, submenuCardHeight});
        y += submenuCardHeight + sectionGap;

        // 4. Deferred loading & scrolling menu.
        placeHeader(deferredHeader_);
        placeTwoCards(deferredCard_, longMenuCard_, 162);

        // 5. Location-aware target & alignment.
        placeHeader(locationHeader_);
        constexpr double locationHeight = 104;
        locationCard_->setFrame({left, y, width, locationHeight});
        const double zoneWidth = width / 3;
        for (size_t index = 0; index < locationZones_.size(); ++index) {
            const double zoneX = index * zoneWidth;
            const double padding = 8;
            locationZones_[index]->setFrame(
                {zoneX + padding,
                 padding,
                 std::max(0.0, zoneWidth - padding * 2),
                 locationHeight - padding * 2}
            );
            locationZoneTitles_[index]->setFrame({6, 20, std::max(0.0, zoneWidth - padding * 2 - 12), 20});
            locationZoneSubtitles_[index]->setFrame({6, 44, std::max(0.0, zoneWidth - padding * 2 - 12), 32});
        }
        y += locationHeight + sectionGap;

        // 6. Collection view items (cell preview, multi-selection, background menu).
        const double resetWidth = 106;
        collectionHeader_->setFrame({left, y, std::max(0.0, width - resetWidth - 8), headerHeight});
        resetGridButton_->setFrame({left + std::max(0.0, width - resetWidth), y - 4, resetWidth, 30});
        y += headerHeight + 8;
        collectionSubtitle_->setFrame({left, y, width, 20});
        y += 26;
        const size_t rows = std::max<size_t>(1, (photos_.size() + 1) / 2);
        const double gridHeight = rows * 116.0 + (rows > 1 ? (rows - 1) * 10.0 : 0.0) + 56.0;
        photoCollection_->setFrame({left, y, width, gridHeight});
        y += gridHeight + 32;

        setContentSize({size.width, y});
    }

    private:
    void build(const std::shared_ptr<ContextMenuDemoView> &self) {
        setBackgroundColor(Color::systemBackground());
        setAlwaysBounceVertical(true);
        const auto weak = std::weak_ptr(self);

        // Live feedback banner.
        statusCard_ = makeRoundedCard(Color::secondarySystemBackground(), 16);
        statusHeading_ = makeGalleryLabel("LAST CONTEXT MENU EVENT", 11, true);
        statusHeading_->setTextColor(Color::secondaryLabel());
        statusText_ = makeGalleryLabel(
            "Press and hold any card for a rich preview, or right-click / Control-click for a compact menu.",
            14,
            false,
            0
        );
        statusCard_->addSubview(statusHeading_);
        statusCard_->addSubview(statusText_);
        addSubview(statusCard_);

        // Section 1: Rich Preview & Standard Menu.
        heroHeader_ = addHeader("Rich Custom Preview & Standard Menu");
        heroCard_ = makeRoundedCard(Color::secondarySystemBackground(), 20);
        heroWallpaper_ = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::Waves);
        heroWallpaper_->setUserInteractionEnabled(false);
        heroCard_->addSubview(heroWallpaper_);

        heroScrim_ = std::make_shared<View>();
        heroScrim_->setBackgroundColor(Color::black().withAlphaComponent(0.42f));
        heroScrim_->setUserInteractionEnabled(false);
        heroCard_->addSubview(heroScrim_);

        heroPill_ = makeRoundedCard(Color::black().withAlphaComponent(0.45f), 14);
        heroPill_->setUserInteractionEnabled(false);
        heroPillLabel_ = makeGalleryLabel("Hold or Right-Click", 12, true);
        heroPillLabel_->setTextColor(Color::white());
        heroPillLabel_->setUserInteractionEnabled(false);
        heroPill_->addSubview(heroPillLabel_);
        heroCard_->addSubview(heroPill_);

        heroTitle_ = makeGalleryLabel("iPadOS Waves", 19, true);
        heroTitle_->setTextColor(Color::white());
        heroTitle_->setUserInteractionEnabled(false);
        heroCard_->addSubview(heroTitle_);

        heroSubtitle_ =
            makeGalleryLabel("Custom expanded preview · tap preview to open · drag to dismiss", 13, false);
        heroSubtitle_->setTextColor(Color::white().withAlphaComponent(0.86f));
        heroSubtitle_->setUserInteractionEnabled(false);
        heroCard_->addSubview(heroSubtitle_);
        addSubview(heroCard_);
        attachMenu(
            heroCard_,
            [weak](ContextMenuInteraction &interaction, ipr::Point) {
                const auto appearance = appearanceLabel(interaction.menuAppearance());
                return ContextMenuConfiguration::create(
                    "contextmenu.hero",
                    [weak]() -> std::shared_ptr<View> {
                        const auto demo = weak.lock();
                        return demo ? demo->makeHeroExpandedPreview() : nullptr;
                    },
                    [weak, appearance](const auto &) {
                        const auto demo = weak.lock();
                        if (!demo) {
                            return std::shared_ptr<Menu>{};
                        }
                        return demo->makeHeroMenu(appearance);
                    }
                );
            },
            "Waves card"
        );
        updateHeroBadge();

        // Section 2: Element Layouts (Palette + Small Row, Keeps Menu Presented + States).
        layoutsHeader_ = addHeader("Element Layouts & Live States");
        paletteCard_ = ShowcaseCard::create(
            "sparkles",
            Color::systemPurple(),
            "Palette & Small Row",
            "Icon palette & compact 4-up actions",
            "Reaction: Heart"
        );
        addSubview(paletteCard_);
        attachMenu(
            paletteCard_,
            [weak](ContextMenuInteraction &interaction, ipr::Point) {
                const auto appearance = appearanceLabel(interaction.menuAppearance());
                return ContextMenuConfiguration::create(
                    "contextmenu.palette", [weak, appearance](const auto &) {
                        const auto demo = weak.lock();
                        return demo ? demo->makePaletteMenu(appearance) : nullptr;
                    }
                );
            },
            "Palette card"
        );

        liveCard_ = ShowcaseCard::create(
            "bell.fill",
            Color::systemOrange(),
            "Keep Open & States",
            "KeepsMenuPresented, On & Mixed checkmarks",
            "Count: 3 · On · Mixed"
        );
        addSubview(liveCard_);
        attachMenu(
            liveCard_,
            [weak](ContextMenuInteraction &interaction, ipr::Point) {
                const auto appearance = appearanceLabel(interaction.menuAppearance());
                return ContextMenuConfiguration::create("contextmenu.live", [weak, appearance](const auto &) {
                    const auto demo = weak.lock();
                    return demo ? demo->makeLiveControlsMenu(appearance) : nullptr;
                });
            },
            "Live Controls card"
        );

        // Section 3: Stacked Submenus & Single Selection.
        submenusHeader_ = addHeader("Stacked Submenus & Single Selection");
        submenuCard_ = ShowcaseCard::create(
            "folder.badge.plus",
            Color::systemBlue(),
            "Nested Submenus & Filters",
            "SingleSelection submenu, 3-level folder hierarchy & inline section headers",
            "Sort: Date (Desc) · Inbox · Flagged"
        );
        addSubview(submenuCard_);
        attachMenu(
            submenuCard_,
            [weak](ContextMenuInteraction &interaction, ipr::Point) {
                const auto appearance = appearanceLabel(interaction.menuAppearance());
                return ContextMenuConfiguration::create(
                    "contextmenu.submenus", [weak, appearance](const auto &) {
                        const auto demo = weak.lock();
                        return demo ? demo->makeSubmenusMenu(appearance) : nullptr;
                    }
                );
            },
            "Submenus card"
        );

        // Section 4: Deferred Elements & Long Scrolling Menu.
        deferredHeader_ = addHeader("Deferred Loading & Scrolling");
        deferredCard_ = ShowcaseCard::create(
            "clock",
            Color::systemTeal(),
            "Deferred Elements",
            "Cached loads once; uncached reloads each open",
            "Uncached loads: 0"
        );
        addSubview(deferredCard_);
        resetCachedDeferredElement();
        attachMenu(
            deferredCard_,
            [weak](ContextMenuInteraction &interaction, ipr::Point) {
                const auto appearance = appearanceLabel(interaction.menuAppearance());
                return ContextMenuConfiguration::create(
                    "contextmenu.deferred", [weak, appearance](const auto &) {
                        const auto demo = weak.lock();
                        return demo ? demo->makeDeferredMenu(appearance) : nullptr;
                    }
                );
            },
            "Deferred card",
            [weak](ContextMenuInteraction &, const ContextMenuConfiguration &) {
                if (const auto demo = weak.lock()) {
                    demo->invalidateDeferredTimers();
                    if (demo->cachedDeferred_ && !demo->cachedDeferred_->isFulfilled()) {
                        demo->resetCachedDeferredElement();
                    }
                }
            }
        );

        longMenuCard_ = ShowcaseCard::create(
            "arrow.up.and.down.text.horizontal",
            Color::systemIndigo(),
            "Scrolling Menu",
            "20 items across 3 sections exceeding 520 pt",
            "Selected: None"
        );
        addSubview(longMenuCard_);
        attachMenu(
            longMenuCard_,
            [weak](ContextMenuInteraction &interaction, ipr::Point) {
                const auto appearance = appearanceLabel(interaction.menuAppearance());
                return ContextMenuConfiguration::create("contextmenu.long", [weak, appearance](const auto &) {
                    const auto demo = weak.lock();
                    return demo ? demo->makeScrollingMenu(appearance) : nullptr;
                });
            },
            "Scrolling Menu card"
        );

        // Section 5: Location-Aware Target.
        locationHeader_ = addHeader("Location-Aware Configuration");
        locationCard_ = makeRoundedCard(Color::secondarySystemBackground(), 18);
        const std::array<std::string, 3> zoneTitles{"Leading Zone", "Disabled Zone", "Trailing Zone"};
        const std::array<std::string, 3> zoneSubtitles{
            "Left-aligned menu", "Returns null\n(no menu)", "Right-aligned menu"
        };
        const std::array<Color, 3> zoneColors{
            Color::systemGreen().withAlphaComponent(0.18f),
            Color::tertiarySystemFill(),
            Color::systemPink().withAlphaComponent(0.18f),
        };
        for (size_t index = 0; index < 3; ++index) {
            auto zone = makeRoundedCard(zoneColors[index], 12);
            zone->setUserInteractionEnabled(false);
            auto title = makeGalleryLabel(zoneTitles[index], 13, true);
            title->setTextAlignment(TextAlignment::Center);
            title->setUserInteractionEnabled(false);
            auto subtitle = makeGalleryLabel(zoneSubtitles[index], 11, false, 2);
            subtitle->setTextColor(Color::secondaryLabel());
            subtitle->setTextAlignment(TextAlignment::Center);
            subtitle->setUserInteractionEnabled(false);
            zone->addSubview(title);
            zone->addSubview(subtitle);
            locationCard_->addSubview(zone);
            locationZones_[index] = zone;
            locationZoneTitles_[index] = title;
            locationZoneSubtitles_[index] = subtitle;
        }
        addSubview(locationCard_);
        attachMenu(
            locationCard_,
            [weak](ContextMenuInteraction &interaction, ipr::Point location)
                -> std::shared_ptr<ContextMenuConfiguration> {
                const auto demo = weak.lock();
                if (!demo) {
                    return nullptr;
                }
                const double width = demo->locationCard_->bounds().size.width;
                if (width <= 0) {
                    return nullptr;
                }
                const double third = width / 3;
                if (location.x >= third && location.x <= third * 2) {
                    demo->setStatus("Middle zone returned null configuration (menu declined).");
                    return nullptr;
                }
                const bool trailing = location.x > third * 2;
                const std::string zoneName = trailing ? "Trailing Zone" : "Leading Zone";
                const std::string pointText =
                    "At (" + std::to_string(static_cast<int>(std::round(location.x))) + ", " +
                    std::to_string(static_cast<int>(std::round(location.y))) + ")";
                const auto appearance = appearanceLabel(interaction.menuAppearance());
                return ContextMenuConfiguration::create(
                    trailing ? "contextmenu.zone.trailing" : "contextmenu.zone.leading",
                    [weak, zoneName, pointText, appearance](const auto &) {
                        const auto report = [weak, zoneName, appearance](std::string actionTitle) {
                            return
                                [weak, zoneName, appearance, actionTitle = std::move(actionTitle)](Action &) {
                                    if (const auto self = weak.lock()) {
                                        self->setStatus(
                                            "Chose “" + actionTitle + "” in " + zoneName + " (" + appearance +
                                            ")."
                                        );
                                    }
                                };
                        };
                        auto inspect = Action::create(
                            "Inspect Point",
                            Image::systemNamed("magnifyingglass"),
                            {},
                            report("Inspect Point")
                        );
                        inspect->setSubtitle(pointText);
                        auto copy = Action::create(
                            "Copy Coordinates",
                            Image::systemNamed("doc.on.doc"),
                            {},
                            report("Copy Coordinates")
                        );
                        return Menu::create(zoneName, {inspect, copy});
                    }
                );
            },
            "Location target"
        );

        // Section 6: Collection View Items (Cell Preview, Multi-Selection & Background Menu).
        collectionHeader_ = addHeader("Collection View Items");
        resetGridButton_ = std::make_shared<Button>(ButtonType::System);
        ButtonConfiguration resetConfiguration;
        resetConfiguration.style = ButtonConfiguration::Style::Gray;
        resetConfiguration.title = "Reset Grid";
        resetConfiguration.cornerRadius = 15;
        resetConfiguration.titleFont = Font::systemFont(12, FontWeight::Semibold);
        resetGridButton_->setConfiguration(resetConfiguration);
        resetGridButton_->setAction([weak](auto) {
            if (const auto self = weak.lock()) {
                self->resetPhotoGrid();
            }
        });
        addSubview(resetGridButton_);

        collectionSubtitle_ = makeGalleryLabel(
            "Tap items to multi-select, then hold or right-click a card or empty space.", 12
        );
        collectionSubtitle_->setTextColor(Color::secondaryLabel());
        addSubview(collectionSubtitle_);

        using Dimension = CollectionLayoutDimension;
        auto layout =
            std::make_shared<CollectionViewCompositionalLayout>([](size_t,
                                                                   const CollectionLayoutEnvironment &) {
                auto item = CollectionLayoutItem::make(
                    {Dimension::fractionalWidth(0.5), Dimension::fractionalHeight(1)}
                );
                auto group = CollectionLayoutGroup::horizontal(
                    {Dimension::fractionalWidth(1), Dimension::absolute(116)}, {item}
                );
                group->setInterItemSpacing(CollectionLayoutSpacing::fixed(10));
                auto section = CollectionLayoutSection::make(group);
                section->setInterGroupSpacing(10);
                section->setContentInsets({10, 10, 46, 10});
                return section;
            });
        photoCollection_ = std::make_shared<CollectionView>(layout);
        photoCollection_->setBackgroundColor(Color::secondarySystemBackground());
        photoCollection_->layer()->setCornerRadius(18);
        photoCollection_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        photoCollection_->setClipsToBounds(true);
        photoCollection_->setScrollEnabled(false);
        photoCollection_->setAllowsMultipleSelection(true);
        photoCollection_->setDelegate(self);
        addSubview(photoCollection_);

        CollectionView::CellRegistration<PhotoGridCell, int> photoCells(
            [weak](PhotoGridCell &cell, const IndexPath &, const int &itemId) {
                if (const auto self = weak.lock()) {
                    if (const auto *item = self->findPhoto(itemId)) {
                        cell.configure(*item);
                    }
                }
            }
        );
        photoDataSource_ = PhotoDataSource::make(
            photoCollection_,
            [photoCells](CollectionView &collection, const IndexPath &indexPath, const int &itemId) {
                return collection.dequeueConfiguredReusableCell(photoCells, indexPath, itemId);
            }
        );
        resetPhotoGrid(false);
    }

    std::shared_ptr<Label> addHeader(std::string text) {
        auto label = makeGalleryLabel(std::move(text), 17, true);
        addSubview(label);
        return label;
    }

    void attachMenu(
        const std::shared_ptr<View> &target,
        ClosureMenuDelegate::ConfigurationBuilder builder,
        std::string targetName,
        ClosureMenuDelegate::LifecycleCallback onEnd = {}
    ) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuDemoView>(shared_from_this()));
        auto delegate = std::make_shared<ClosureMenuDelegate>(
            std::move(builder),
            [weak, targetName](ContextMenuInteraction &interaction, const ContextMenuConfiguration &) {
                if (const auto self = weak.lock()) {
                    self->setStatus(
                        "Opened " + targetName + " (" + appearanceLabel(interaction.menuAppearance()) + ")."
                    );
                }
            },
            std::move(onEnd),
            [weak, targetName](ContextMenuInteraction &, const ContextMenuConfiguration &) {
                if (const auto self = weak.lock()) {
                    self->setStatus("Committed preview action on " + targetName + ".");
                }
            }
        );
        target->addInteraction(std::make_shared<ContextMenuInteraction>(delegate));
        menuDelegates_.push_back(std::move(delegate));
    }

    std::shared_ptr<View> makeHeroExpandedPreview() const {
        constexpr double previewWidth = 328;
        constexpr double previewHeight = 276;
        auto container = makeRoundedCard(Color::secondarySystemBackground(), 22);
        container->setBounds({0, 0, previewWidth, previewHeight});

        auto wallpaper = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::Waves);
        wallpaper->setFrame({0, 0, previewWidth, 196});
        container->addSubview(wallpaper);

        auto topBadge = makeRoundedCard(Color::black().withAlphaComponent(0.52f), 13);
        topBadge->setFrame({14, 14, 152, 26});
        auto topBadgeLabel = makeGalleryLabel("Tap Preview to Open", 12, true);
        topBadgeLabel->setTextColor(Color::white());
        topBadgeLabel->setTextAlignment(TextAlignment::Center);
        topBadgeLabel->setFrame({8, 3, 136, 20});
        topBadge->addSubview(topBadgeLabel);
        container->addSubview(topBadge);

        auto title = makeGalleryLabel("iPadOS Waves", 18, true);
        title->setFrame({16, 208, previewWidth - 32, 22});
        container->addSubview(title);

        std::string meta = "3840 × 2160 · 12.4 MB";
        if (heroFavorited_) {
            meta += " · Favorited";
        }
        if (heroPinned_) {
            meta += " · Pinned";
        }
        auto subtitle = makeGalleryLabel(std::move(meta), 13, false);
        subtitle->setTextColor(Color::secondaryLabel());
        subtitle->setFrame({16, 234, previewWidth - 32, 20});
        container->addSubview(subtitle);
        return container;
    }

    void setStatus(std::string text) {
        statusText_->setText(std::move(text));
        setNeedsLayout();
    }

    void updateHeroBadge() {
        std::string badge;
        if (heroFavorited_) {
            badge = "Favorited";
        }
        if (heroPinned_) {
            if (!badge.empty()) {
                badge += " · ";
            }
            badge += "Pinned";
        }
        heroPillLabel_->setText(badge.empty() ? "Hold or Right-Click" : badge);
        setNeedsLayout();
    }

    void updatePaletteStatus() {
        paletteCard_->setStatus("Reaction: " + paletteReaction_);
    }

    void updateLiveCardStatus() {
        const char *mixedText = mixedState_ == MenuElementState::On      ? "On"
                                : mixedState_ == MenuElementState::Mixed ? "Mixed"
                                                                         : "Off";
        liveCard_->setStatus(
            "Count: " + std::to_string(counter_) + " · " + (notificationsEnabled_ ? "On" : "Off") + " · " +
            mixedText
        );
    }

    void updateSubmenusStatus() {
        std::string text =
            "Sort: " + sortField_ + " (" + (sortAscending_ ? "Asc" : "Desc") + ") · " + folder_;
        if (filterFlagged_) {
            text += " · Flagged";
        }
        if (filterUnread_) {
            text += " · Unread";
        }
        submenuCard_->setStatus(std::move(text));
    }

    std::shared_ptr<Menu> makeHeroMenu(const std::string &appearance) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuDemoView>(shared_from_this()));
        const auto report = [weak, appearance](std::string title) {
            return [weak, appearance, title = std::move(title)](Action &) {
                if (const auto self = weak.lock()) {
                    self->setStatus("Chose “" + title + "” on Waves card (" + appearance + ").");
                }
            };
        };

        auto quickRow = Menu::create(
            {},
            nullptr,
            {},
            MenuOptions::DisplayInline,
            {Action::create("Copy", Image::systemNamed("doc.on.doc"), {}, report("Copy")),
             Action::create("Share", Image::systemNamed("square.and.arrow.up"), {}, report("Share")),
             Action::create(
                 "Duplicate", Image::systemNamed("plus.square.on.square"), {}, report("Duplicate")
             )}
        );
        quickRow->setPreferredElementSize(MenuElementSize::Medium);

        auto favorite = Action::create(
            heroFavorited_ ? "Unfavorite" : "Favorite",
            Image::systemNamed("heart"),
            {},
            [weak, appearance](Action &) {
                if (const auto self = weak.lock()) {
                    self->heroFavorited_ = !self->heroFavorited_;
                    self->updateHeroBadge();
                    self->setStatus(
                        std::string(self->heroFavorited_ ? "Favorited" : "Unfavorited") + " Waves card (" +
                        appearance + ")."
                    );
                }
            }
        );
        favorite->setSelectedImage(Image::systemNamed("heart.fill"));
        favorite->setState(heroFavorited_ ? MenuElementState::On : MenuElementState::Off);

        auto pin = Action::create(
            heroPinned_ ? "Unpin" : "Pin to Top",
            Image::systemNamed("pin"),
            {},
            [weak, appearance](Action &) {
                if (const auto self = weak.lock()) {
                    self->heroPinned_ = !self->heroPinned_;
                    self->updateHeroBadge();
                    self->setStatus(
                        std::string(self->heroPinned_ ? "Pinned" : "Unpinned") + " Waves card (" +
                        appearance + ")."
                    );
                }
            }
        );
        pin->setState(heroPinned_ ? MenuElementState::On : MenuElementState::Off);

        auto download = Action::create(
            "Download Original", Image::systemNamed("doc.badge.plus"), {}, report("Download Original")
        );
        download->setSubtitle("Full resolution · 12.4 MB");

        auto archive = Action::create("Archive", Image::systemNamed("archivebox"), {}, report("Archive"));
        archive->setAttributes(MenuElementAttributes::Disabled);

        auto remove = Action::create("Delete", Image::systemNamed("trash"), {}, report("Delete"));
        remove->setAttributes(MenuElementAttributes::Destructive);

        return Menu::create(
            "iPadOS Waves",
            {quickRow,
             Menu::create({}, nullptr, {}, MenuOptions::DisplayInline, {favorite, pin, download}),
             Menu::create({}, nullptr, {}, MenuOptions::DisplayInline, {archive, remove})}
        );
    }

    std::shared_ptr<Menu> makePaletteMenu(const std::string &appearance) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuDemoView>(shared_from_this()));
        const auto makeReaction = [&](std::string name, const char *symbol) {
            auto item = Action::create(
                name, Image::systemNamed(symbol), {}, [weak, appearance, name](Action &performed) {
                    performed.setState(MenuElementState::On);
                    if (const auto self = weak.lock()) {
                        self->paletteReaction_ = name;
                        self->updatePaletteStatus();
                        self->setStatus("Palette selected “" + name + "” (" + appearance + ").");
                    }
                }
            );
            item->setAttributes(MenuElementAttributes::KeepsMenuPresented);
            if (paletteReaction_ == name) {
                item->setState(MenuElementState::On);
            }
            return item;
        };

        auto palette = Menu::create(
            {},
            nullptr,
            {},
            MenuOptions::DisplayInline | MenuOptions::DisplayAsPalette | MenuOptions::SingleSelection,
            {makeReaction("Heart", "heart.fill"),
             makeReaction("Star", "star"),
             makeReaction("Bookmark", "bookmark"),
             makeReaction("Flag", "flag")}
        );

        const auto report = [weak, appearance](std::string title) {
            return [weak, appearance, title = std::move(title)](Action &) {
                if (const auto self = weak.lock()) {
                    self->setStatus("Chose “" + title + "” (" + appearance + ").");
                }
            };
        };

        auto trash = Action::create("Delete", Image::systemNamed("trash"), {}, report("Delete"));
        trash->setAttributes(MenuElementAttributes::Destructive);
        auto smallRow = Menu::create(
            {},
            nullptr,
            {},
            MenuOptions::DisplayInline,
            {Action::create("Cut", Image::systemNamed("scissors"), {}, report("Cut")),
             Action::create("Copy", Image::systemNamed("doc.on.doc"), {}, report("Copy")),
             Action::create("Paste", Image::systemNamed("doc.on.clipboard"), {}, report("Paste")),
             trash}
        );
        smallRow->setPreferredElementSize(MenuElementSize::Small);

        auto tag = Action::create("Tag Item", Image::systemNamed("tag"), {}, report("Tag Item"));
        tag->setSubtitle("Apply quick label");
        auto inspect =
            Action::create("Inspect", Image::systemNamed("magnifyingglass"), {}, report("Inspect"));

        return Menu::create(
            "Palette & Small Row",
            {palette, smallRow, Menu::create("More", nullptr, {}, MenuOptions::DisplayInline, {tag, inspect})}
        );
    }

    std::shared_ptr<Menu> makeLiveControlsMenu(const std::string &appearance) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuDemoView>(shared_from_this()));
        auto increment =
            Action::create("Increment (+1)", Image::systemNamed("plus"), {}, [weak, appearance](Action &) {
                if (const auto self = weak.lock()) {
                    ++self->counter_;
                    self->updateLiveCardStatus();
                    self->setStatus(
                        "Counter incremented to " + std::to_string(self->counter_) + " (" + appearance + ")."
                    );
                }
            });
        increment->setAttributes(MenuElementAttributes::KeepsMenuPresented);

        auto decrement =
            Action::create("Decrement (-1)", Image::systemNamed("minus"), {}, [weak, appearance](Action &) {
                if (const auto self = weak.lock()) {
                    self->counter_ = std::max(0, self->counter_ - 1);
                    self->updateLiveCardStatus();
                    self->setStatus(
                        "Counter decremented to " + std::to_string(self->counter_) + " (" + appearance + ")."
                    );
                }
            });
        decrement->setAttributes(MenuElementAttributes::KeepsMenuPresented);

        auto notifications = Action::create(
            "Notifications", Image::systemNamed("bell.fill"), {}, [weak, appearance](Action &performed) {
                const bool enabled = performed.state() != MenuElementState::On;
                performed.setState(enabled ? MenuElementState::On : MenuElementState::Off);
                if (const auto self = weak.lock()) {
                    self->notificationsEnabled_ = enabled;
                    self->updateLiveCardStatus();
                    self->setStatus(
                        std::string("Notifications ") + (enabled ? "enabled" : "disabled") + " (" +
                        appearance + ")."
                    );
                }
            }
        );
        notifications->setAttributes(MenuElementAttributes::KeepsMenuPresented);
        notifications->setState(notificationsEnabled_ ? MenuElementState::On : MenuElementState::Off);

        auto mixed = Action::create(
            "Mixed Selection",
            Image::systemNamed("circlebadge.fill"),
            {},
            [weak, appearance](Action &performed) {
                const MenuElementState next =
                    performed.state() == MenuElementState::Off     ? MenuElementState::Mixed
                    : performed.state() == MenuElementState::Mixed ? MenuElementState::On
                                                                   : MenuElementState::Off;
                performed.setState(next);
                if (const auto self = weak.lock()) {
                    self->mixedState_ = next;
                    self->updateLiveCardStatus();
                    const char *name = next == MenuElementState::On      ? "On"
                                       : next == MenuElementState::Mixed ? "Mixed"
                                                                         : "Off";
                    self->setStatus(std::string("Mixed item set to ") + name + " (" + appearance + ").");
                }
            }
        );
        mixed->setAttributes(MenuElementAttributes::KeepsMenuPresented);
        mixed->setState(mixedState_);

        auto reset =
            Action::create("Reset Counter", Image::systemNamed("trash"), {}, [weak, appearance](Action &) {
                if (const auto self = weak.lock()) {
                    self->counter_ = 3;
                    self->notificationsEnabled_ = true;
                    self->mixedState_ = MenuElementState::Mixed;
                    self->updateLiveCardStatus();
                    self->setStatus("Reset live controls (" + appearance + ").");
                }
            });
        reset->setAttributes(MenuElementAttributes::Destructive);

        return Menu::create(
            "Live Controls",
            {Menu::create(
                 "Counter (Stays Open)", nullptr, {}, MenuOptions::DisplayInline, {increment, decrement}
             ),
             Menu::create("Element States", nullptr, {}, MenuOptions::DisplayInline, {notifications, mixed}),
             Menu::create({}, nullptr, {}, MenuOptions::DisplayInline, {reset})}
        );
    }

    std::shared_ptr<Menu> makeSubmenusMenu(const std::string &appearance) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuDemoView>(shared_from_this()));
        const auto makeSort = [&](std::string field) {
            auto item = Action::create(field, [weak, appearance, field](Action &) {
                if (const auto self = weak.lock()) {
                    self->sortField_ = field;
                    self->updateSubmenusStatus();
                    self->setStatus("Sort field set to " + field + " (" + appearance + ").");
                }
            });
            if (sortField_ == field) {
                item->setState(MenuElementState::On);
            }
            return item;
        };

        auto ascending = Action::create("Ascending", [weak, appearance](Action &) {
            if (const auto self = weak.lock()) {
                self->sortAscending_ = true;
                self->updateSubmenusStatus();
                self->setStatus("Sort order set to Ascending (" + appearance + ").");
            }
        });
        auto descending = Action::create("Descending", [weak, appearance](Action &) {
            if (const auto self = weak.lock()) {
                self->sortAscending_ = false;
                self->updateSubmenusStatus();
                self->setStatus("Sort order set to Descending (" + appearance + ").");
            }
        });
        (sortAscending_ ? ascending : descending)->setState(MenuElementState::On);

        auto sortMenu = Menu::create(
            "Sort By",
            Image::systemNamed("arrow.up.arrow.down"),
            {},
            MenuOptions::None,
            {Menu::create(
                 {},
                 nullptr,
                 {},
                 MenuOptions::DisplayInline | MenuOptions::SingleSelection,
                 {makeSort("Name"), makeSort("Date"), makeSort("Size"), makeSort("Kind")}
             ),
             Menu::create(
                 "Order",
                 nullptr,
                 {},
                 MenuOptions::DisplayInline | MenuOptions::SingleSelection,
                 {ascending, descending}
             )}
        );

        const auto makeFolder = [&](std::string name, const char *symbol) {
            auto item =
                Action::create(name, Image::systemNamed(symbol), {}, [weak, appearance, name](Action &) {
                    if (const auto self = weak.lock()) {
                        self->folder_ = name;
                        self->updateSubmenusStatus();
                        self->setStatus("Moved to “" + name + "” (" + appearance + ").");
                    }
                });
            if (folder_ == name) {
                item->setState(MenuElementState::On);
            }
            return item;
        };

        auto deleteArchive = Action::create(
            "Delete Permanently", Image::systemNamed("trash"), {}, [weak, appearance](Action &) {
                if (const auto self = weak.lock()) {
                    self->setStatus("Chose “Delete Permanently” (" + appearance + ").");
                }
            }
        );
        deleteArchive->setAttributes(MenuElementAttributes::Destructive);

        auto archiveSubmenu = Menu::create(
            "Archive",
            Image::systemNamed("archivebox"),
            {},
            MenuOptions::Destructive,
            {makeFolder("Archive", "archivebox"), deleteArchive}
        );
        auto projectsSubmenu = Menu::create(
            "Projects",
            Image::systemNamed("square.grid.2x2"),
            {},
            MenuOptions::None,
            {makeFolder("Design System", "sparkles"), makeFolder("KitGallery", "photo"), archiveSubmenu}
        );
        auto moveMenu = Menu::create(
            "Move to Folder",
            Image::systemNamed("folder.badge.plus"),
            {},
            MenuOptions::None,
            {makeFolder("Inbox", "house.fill"), makeFolder("Favorites", "star"), projectsSubmenu}
        );

        auto unread =
            Action::create("Unread Only", Image::systemNamed("1.circle"), {}, [weak, appearance](Action &) {
                if (const auto self = weak.lock()) {
                    self->filterUnread_ = !self->filterUnread_;
                    self->updateSubmenusStatus();
                    self->setStatus(
                        std::string("Unread filter ") + (self->filterUnread_ ? "on" : "off") + " (" +
                        appearance + ")."
                    );
                }
            });
        unread->setState(filterUnread_ ? MenuElementState::On : MenuElementState::Off);

        auto flagged =
            Action::create("Flagged", Image::systemNamed("flag"), {}, [weak, appearance](Action &) {
                if (const auto self = weak.lock()) {
                    self->filterFlagged_ = !self->filterFlagged_;
                    self->updateSubmenusStatus();
                    self->setStatus(
                        std::string("Flagged filter ") + (self->filterFlagged_ ? "on" : "off") + " (" +
                        appearance + ")."
                    );
                }
            });
        flagged->setState(filterFlagged_ ? MenuElementState::On : MenuElementState::Off);

        return Menu::create(
            "Organization",
            {sortMenu,
             moveMenu,
             Menu::create("Quick Filters", nullptr, {}, MenuOptions::DisplayInline, {unread, flagged})}
        );
    }

    void resetCachedDeferredElement() {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuDemoView>(shared_from_this()));
        cachedDeferred_ = DeferredMenuElement::create([weak](DeferredMenuElement::Completion completion) {
            const auto self = weak.lock();
            if (!self) {
                return;
            }
            self->scheduleDeferred(deferredDelaySeconds, [weak, completion = std::move(completion)] {
                const auto demo = weak.lock();
                if (!demo) {
                    return;
                }
                auto item = Action::create("Cached Result", Image::systemNamed("star"), {}, [weak](Action &) {
                    if (const auto view = weak.lock()) {
                        view->setStatus("Chose “Cached Result” from DeferredMenuElement.");
                    }
                });
                item->setSubtitle("Loaded once and reused");
                completion({item});
            });
        });
    }

    std::shared_ptr<Menu> makeDeferredMenu(const std::string &appearance) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuDemoView>(shared_from_this()));
        auto uncached =
            DeferredMenuElement::createUncached([weak,
                                                 appearance](DeferredMenuElement::Completion completion) {
                const auto self = weak.lock();
                if (!self) {
                    return;
                }
                self->scheduleDeferred(
                    deferredDelaySeconds, [weak, appearance, completion = std::move(completion)] {
                        const auto demo = weak.lock();
                        if (!demo) {
                            return;
                        }
                        const int loadNumber = ++demo->uncachedLoadCount_;
                        demo->deferredCard_->setStatus("Uncached loads: " + std::to_string(loadNumber));
                        auto first = Action::create(
                            "Fresh Suggestion #" + std::to_string(loadNumber),
                            Image::systemNamed("clock"),
                            {},
                            [weak, appearance, loadNumber](Action &) {
                                if (const auto view = weak.lock()) {
                                    view->setStatus(
                                        "Chose “Fresh Suggestion #" + std::to_string(loadNumber) + "” (" +
                                        appearance + ")."
                                    );
                                }
                            }
                        );
                        auto second = Action::create(
                            "Recent Contact",
                            Image::systemNamed("person.crop.circle"),
                            {},
                            [weak, appearance](Action &) {
                                if (const auto view = weak.lock()) {
                                    view->setStatus("Chose “Recent Contact” (" + appearance + ").");
                                }
                            }
                        );
                        completion({first, second});
                    }
                );
            });

        auto clearCache = Action::create(
            "Clear Cached Result", Image::systemNamed("trash"), {}, [weak, appearance](Action &) {
                if (const auto self = weak.lock()) {
                    self->resetCachedDeferredElement();
                    self->setStatus("Cleared cached deferred menu element (" + appearance + ").");
                }
            }
        );
        clearCache->setAttributes(MenuElementAttributes::Destructive);

        return Menu::create(
            "Deferred Menu",
            {Menu::create("Cached", nullptr, {}, MenuOptions::DisplayInline, {cachedDeferred_}),
             Menu::create("Uncached", nullptr, {}, MenuOptions::DisplayInline, {uncached}),
             Menu::create({}, nullptr, {}, MenuOptions::DisplayInline, {clearCache})}
        );
    }

    void scheduleDeferred(double delaySeconds, std::function<void()> block) {
        const auto dispatcher = EventDispatcher::eventDispatcherForView(*this);
        if (!dispatcher) {
            block();
            return;
        }
        auto timer = Timer::create(delaySeconds, false, [block = std::move(block)](Timer &) { block(); });
        pendingTimers_.push_back(timer);
        dispatcher->addTimer(timer);
    }

    void invalidateDeferredTimers() {
        for (const auto &timer : pendingTimers_) {
            if (timer) {
                timer->invalidate();
            }
        }
        pendingTimers_.clear();
    }

    std::shared_ptr<Menu> makeScrollingMenu(const std::string &appearance) {
        const auto weak = std::weak_ptr(std::static_pointer_cast<ContextMenuDemoView>(shared_from_this()));
        const auto makeItem = [&](std::string title, const char *symbol) {
            auto item =
                Action::create(title, Image::systemNamed(symbol), {}, [weak, appearance, title](Action &) {
                    if (const auto self = weak.lock()) {
                        self->lastLongMenuItem_ = title;
                        self->longMenuCard_->setStatus("Selected: " + title);
                        self->setStatus("Chose “" + title + "” from scrolling menu (" + appearance + ").");
                    }
                });
            if (lastLongMenuItem_ == title) {
                item->setState(MenuElementState::On);
            }
            return item;
        };

        std::vector<std::shared_ptr<MenuElement>> bookmarks;
        for (int index = 1; index <= 7; ++index) {
            bookmarks.push_back(makeItem("Bookmark " + std::to_string(index), "bookmark"));
        }
        std::vector<std::shared_ptr<MenuElement>> recents;
        for (int index = 1; index <= 7; ++index) {
            recents.push_back(makeItem("Recent Document " + std::to_string(index), "doc.on.doc"));
        }
        std::vector<std::shared_ptr<MenuElement>> tags;
        for (int index = 1; index <= 6; ++index) {
            tags.push_back(makeItem("Tag Group " + std::to_string(index), "tag"));
        }

        return Menu::create(
            "Scrolling Menu (20 Items)",
            {Menu::create("Bookmarks", nullptr, {}, MenuOptions::DisplayInline, std::move(bookmarks)),
             Menu::create("Recent Files", nullptr, {}, MenuOptions::DisplayInline, std::move(recents)),
             Menu::create("Tags", nullptr, {}, MenuOptions::DisplayInline, std::move(tags))}
        );
    }

    PhotoItem *findPhoto(int id) {
        for (auto &item : photos_) {
            if (item.id == id) {
                return &item;
            }
        }
        return nullptr;
    }

    const PhotoItem *findPhoto(int id) const {
        for (const auto &item : photos_) {
            if (item.id == id) {
                return &item;
            }
        }
        return nullptr;
    }

    void applyPhotoSnapshot(bool animated) {
        DiffableDataSourceSnapshot<PhotoGridSection, int> snapshot;
        snapshot.appendSections({PhotoGridSection::Main});
        std::vector<int> ids;
        ids.reserve(photos_.size());
        for (const auto &item : photos_) {
            ids.push_back(item.id);
        }
        snapshot.appendItems(ids, PhotoGridSection::Main);
        photoDataSource_->apply(snapshot, animated);
        updateCollectionHeader();
        setNeedsLayout();
    }

    void resetPhotoGrid(bool report = true) {
        photos_ = {
            {1, "Waves", GalleryWallpaper::Waves, true},
            {2, "Circles Blue", GalleryWallpaper::CirclesBlue, false},
            {3, "Circles Pink", GalleryWallpaper::CirclesPink, false},
            {4, "Mini Purple", GalleryWallpaper::MiniPurple, false},
        };
        nextPhotoId_ = 5;
        clearPhotoSelection(false);
        applyPhotoSnapshot(false);
        if (report) {
            setStatus("Reset photo grid to 4 items.");
        }
    }

    void addPhotoItem() {
        constexpr std::array<GalleryWallpaper, 4> wallpapers{
            GalleryWallpaper::Waves,
            GalleryWallpaper::CirclesBlue,
            GalleryWallpaper::CirclesPink,
            GalleryWallpaper::MiniPurple,
        };
        const auto wallpaper = wallpapers[(nextPhotoId_ - 1) % wallpapers.size()];
        photos_.push_back({nextPhotoId_, "Photo " + std::to_string(nextPhotoId_), wallpaper, false});
        ++nextPhotoId_;
        applyPhotoSnapshot(true);
        setStatus("Added a photo from Collection View background menu.");
    }

    void setPhotosFavorited(const std::vector<int> &ids, bool favorited) {
        for (const int id : ids) {
            if (auto *item = findPhoto(id)) {
                item->favorited = favorited;
            }
        }
        auto snapshot = photoDataSource_->snapshot();
        snapshot.reconfigureItems(ids);
        photoDataSource_->apply(snapshot, false);
        setStatus(
            std::string(favorited ? "Favorited " : "Unfavorited ") + std::to_string(ids.size()) +
            (ids.size() == 1 ? " photo." : " photos.")
        );
    }

    void duplicatePhotos(const std::vector<int> &ids) {
        for (const int id : ids) {
            if (const auto *source = findPhoto(id)) {
                photos_.push_back(
                    {nextPhotoId_, source->title + " Copy", source->wallpaper, source->favorited}
                );
                ++nextPhotoId_;
            }
        }
        applyPhotoSnapshot(true);
        setStatus("Duplicated " + std::to_string(ids.size()) + (ids.size() == 1 ? " photo." : " photos."));
    }

    void removePhotos(const std::vector<int> &ids) {
        std::erase_if(photos_, [&](const PhotoItem &item) {
            return std::find(ids.begin(), ids.end(), item.id) != ids.end();
        });
        applyPhotoSnapshot(true);
        setStatus("Removed " + std::to_string(ids.size()) + (ids.size() == 1 ? " photo." : " photos."));
    }

    void selectAllPhotos() {
        for (size_t index = 0; index < photos_.size(); ++index) {
            photoCollection_->selectItemAtIndexPath(
                IndexPath{0, index}, false, CollectionViewScrollPosition::None
            );
        }
        updateCollectionHeader();
        setStatus("Selected all " + std::to_string(photos_.size()) + " photos.");
    }

    void clearPhotoSelection(bool report = true) {
        for (const auto &path : photoCollection_->indexPathsForSelectedItems()) {
            photoCollection_->deselectItemAtIndexPath(path, false);
        }
        updateCollectionHeader();
        if (report) {
            setStatus("Cleared photo selection.");
        }
    }

    void updateCollectionHeader() {
        const size_t selectedCount = photoCollection_->indexPathsForSelectedItems().size();
        if (selectedCount > 0) {
            collectionSubtitle_->setText(
                std::to_string(selectedCount) +
                " selected — hold or right-click a selected card for batch menu."
            );
        } else {
            collectionSubtitle_->setText(
                "Tap items to multi-select, then hold or right-click a card or empty space."
            );
        }
    }

    std::shared_ptr<View> statusCard_;
    std::shared_ptr<Label> statusHeading_;
    std::shared_ptr<Label> statusText_;

    std::shared_ptr<Label> heroHeader_;
    std::shared_ptr<View> heroCard_;
    std::shared_ptr<GalleryWallpaperView> heroWallpaper_;
    std::shared_ptr<View> heroScrim_;
    std::shared_ptr<View> heroPill_;
    std::shared_ptr<Label> heroPillLabel_;
    std::shared_ptr<Label> heroTitle_;
    std::shared_ptr<Label> heroSubtitle_;

    std::shared_ptr<Label> layoutsHeader_;
    std::shared_ptr<ShowcaseCard> paletteCard_;
    std::shared_ptr<ShowcaseCard> liveCard_;

    std::shared_ptr<Label> submenusHeader_;
    std::shared_ptr<ShowcaseCard> submenuCard_;

    std::shared_ptr<Label> deferredHeader_;
    std::shared_ptr<ShowcaseCard> deferredCard_;
    std::shared_ptr<ShowcaseCard> longMenuCard_;

    std::shared_ptr<Label> locationHeader_;
    std::shared_ptr<View> locationCard_;
    std::array<std::shared_ptr<View>, 3> locationZones_;
    std::array<std::shared_ptr<Label>, 3> locationZoneTitles_;
    std::array<std::shared_ptr<Label>, 3> locationZoneSubtitles_;

    std::shared_ptr<Label> collectionHeader_;
    std::shared_ptr<Button> resetGridButton_;
    std::shared_ptr<Label> collectionSubtitle_;
    std::shared_ptr<CollectionView> photoCollection_;
    std::shared_ptr<PhotoDataSource> photoDataSource_;

    std::vector<std::shared_ptr<ContextMenuInteractionDelegate>> menuDelegates_;
    std::shared_ptr<DeferredMenuElement> cachedDeferred_;
    std::vector<std::shared_ptr<Timer>> pendingTimers_;

    bool heroFavorited_ = true;
    bool heroPinned_ = false;
    std::string paletteReaction_ = "Heart";
    int counter_ = 3;
    bool notificationsEnabled_ = true;
    MenuElementState mixedState_ = MenuElementState::Mixed;
    std::string sortField_ = "Date";
    bool sortAscending_ = false;
    std::string folder_ = "Inbox";
    bool filterUnread_ = false;
    bool filterFlagged_ = true;
    int uncachedLoadCount_ = 0;
    std::string lastLongMenuItem_;
    std::vector<PhotoItem> photos_;
    int nextPhotoId_ = 5;
};

} // namespace

std::shared_ptr<uiui::View> makeContextMenuDemo() {
    return ContextMenuDemoView::create();
}
