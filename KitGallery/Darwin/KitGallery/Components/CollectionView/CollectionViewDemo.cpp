//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/CollectionView/CollectionViewDemo.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Text/GalleryLabel.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Wallpaper/GalleryWallpaper.h"
#include "UiUi/Menus/Action/Action.h"
#include "UiUi/Menus/ContextMenuConfiguration/ContextMenuConfiguration.h"
#include "UiUi/Views/CollectionView/CollectionView.h"
#include "UiUi/Views/CollectionViewListCell/CollectionViewListCell.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionViewCompositionalLayout.h"
#include "UiUi/Views/CollectionViewDiffableDataSource/CollectionViewDiffableDataSource.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include <string>

namespace {

using namespace uiui;

enum class DemoSection { Featured, Grid, List, Actions };

// A card with a title; featured cards carry an iPadOS wallpaper backdrop, and selection tints it.
class CardCell final : public CollectionViewCell {
    public:
    void configure(const std::string &title, Color color, double fontSize) {
        if (!title_) {
            setUp();
        }
        wallpaper_->setHidden(true);
        badge_->setHidden(true);
        backgroundView()->setBackgroundColor(color);
        title_->setFont(uiui::Font::systemFont(fontSize, uiui::FontWeight::Bold));
        title_->setTextColor(Color::label());
        title_->setText(title);
        title_->setFrame({14, 12, 220, 28});
    }

    void configureFeatured(const std::string &title, GalleryWallpaper wallpaper) {
        if (!title_) {
            setUp();
        }
        wallpaper_->setWallpaper(wallpaper);
        wallpaper_->setHidden(false);
        badge_->setHidden(false);
        backgroundView()->setBackgroundColor(Color::clear());
        title_->setFont(uiui::Font::systemFont(19, uiui::FontWeight::Bold));
        title_->setTextColor(Color::white());
        title_->setText(title);
        const auto measured = title_->sizeThatFits({260, 28});
        badge_->setFrame({12, 12, measured.width + 24, 34});
        title_->setFrame({24, 15, measured.width + 4, 28});
    }

    protected:
    void layoutSubviews() override {
        CollectionViewCell::layoutSubviews();
        if (wallpaper_) {
            wallpaper_->setFrame(backgroundView()->bounds());
        }
    }

    private:
    void setUp() {
        auto background = std::make_shared<View>();
        background->layer()->setCornerRadius(16);
        background->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        background->setClipsToBounds(true);
        wallpaper_ = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::Waves);
        wallpaper_->setHidden(true);
        background->addSubview(wallpaper_);
        setBackgroundView(background);
        auto selected = std::make_shared<View>();
        selected->setBackgroundColor(Color::systemBlue().withAlphaComponent(0.28f));
        selected->layer()->setCornerRadius(16);
        selected->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        setSelectedBackgroundView(selected);
        badge_ = std::make_shared<View>();
        badge_->setBackgroundColor(Color::black().withAlphaComponent(0.36f));
        badge_->layer()->setCornerRadius(17);
        badge_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        badge_->setHidden(true);
        contentView()->addSubview(badge_);
        title_ = std::make_shared<Label>();
        contentView()->addSubview(title_);
    }

    std::shared_ptr<GalleryWallpaperView> wallpaper_;
    std::shared_ptr<View> badge_;
    std::shared_ptr<Label> title_;
};

class HeaderView final : public CollectionReusableView {
    public:
    void configure(const std::string &title) {
        if (!title_) {
            setBackgroundColor(Color::systemBackground().withAlphaComponent(0.92f));
            title_ = makeGalleryLabel({}, 17, true);
            addSubview(title_);
        }
        title_->setText(title);
        title_->setFrame({4, 8, 300, 26});
    }

    private:
    std::shared_ptr<Label> title_;
};

std::shared_ptr<CollectionLayoutSection> featuredSection() {
    using Dimension = CollectionLayoutDimension;
    auto item = CollectionLayoutItem::make({Dimension::fractionalWidth(1), Dimension::fractionalHeight(1)});
    auto group = CollectionLayoutGroup::horizontal(
        {Dimension::fractionalWidth(0.8), Dimension::absolute(150)}, {item}
    );
    auto section = CollectionLayoutSection::make(group);
    section->setOrthogonalScrollingBehavior(
        CollectionLayoutSectionOrthogonalScrollingBehavior::GroupPagingCentered
    );
    section->setInterGroupSpacing(12);
    section->setContentInsets({8, 16, 16, 16});
    // Cards shrink as they leave the center.
    section->setVisibleItemsInvalidationHandler([](std::vector<CollectionLayoutVisibleItem> &items,
                                                   ipr::Point offset,
                                                   const CollectionLayoutEnvironment &environment) {
        const double center = offset.x + environment.container.contentSize.width / 2;
        for (auto &item : items) {
            if (item.representedElementCategory() != CollectionElementCategory::Cell) {
                continue;
            }
            const double distance =
                std::abs(item.center().x - center) / environment.container.contentSize.width;
            const double scale = std::max(0.86, 1 - distance * 0.25);
            item.setTransform3D(ipr::Transform3D::scale(scale, scale));
        }
    });
    return section;
}

std::shared_ptr<CollectionLayoutSection> gridSection(const CollectionLayoutEnvironment &environment) {
    using Dimension = CollectionLayoutDimension;
    const double columns = environment.container.contentSize.width > 600 ? 4 : 3;
    auto item =
        CollectionLayoutItem::make({Dimension::fractionalWidth(1 / columns), Dimension::fractionalHeight(1)});
    item->setContentInsets({4, 4, 4, 4});
    auto group = CollectionLayoutGroup::horizontal(
        {Dimension::fractionalWidth(1), Dimension::fractionalWidth(1 / columns)}, {item}
    );
    auto section = CollectionLayoutSection::make(group);
    section->setContentInsets({8, 20, 20, 20});
    auto background = CollectionLayoutDecorationItem::background("background");
    background->setContentInsets({0, 8, 8, 8});
    section->setDecorationItems({background});
    return section;
}

std::shared_ptr<CollectionLayoutSection> listSection() {
    using Dimension = CollectionLayoutDimension;
    auto item = CollectionLayoutItem::make({Dimension::fractionalWidth(1), Dimension::absolute(56)});
    auto group =
        CollectionLayoutGroup::vertical({Dimension::fractionalWidth(1), Dimension::absolute(56)}, {item});
    auto section = CollectionLayoutSection::make(group);
    section->setInterGroupSpacing(8);
    section->setContentInsets({8, 16, 24, 16});
    return section;
}

class CollectionViewDemo final : public View, public CollectionViewDelegate {
    public:
    using DataSource = CollectionViewDiffableDataSource<DemoSection, int>;

    void configure() {
        using Dimension = CollectionLayoutDimension;
        auto header = CollectionLayoutBoundarySupplementaryItem::make(
            {Dimension::fractionalWidth(1), Dimension::absolute(42)},
            CollectionElementKindSectionHeader,
            RectAlignment::Top
        );
        header->setPinToVisibleBounds(true);
        const auto self = std::static_pointer_cast<CollectionViewDemo>(shared_from_this());
        const auto weak = std::weak_ptr(self);
        CollectionLayoutListConfiguration actions(CollectionLayoutListAppearance::InsetGrouped);
        actions.trailingSwipeActionsConfigurationProvider =
            [weak](const IndexPath &path) -> std::optional<SwipeActionsConfiguration> {
            const auto demo = weak.lock();
            const auto item = demo && demo->dataSource_ ? demo->dataSource_->itemIdentifierForIndexPath(path)
                                                        : std::nullopt;
            if (!item) {
                return std::nullopt;
            }
            auto action = std::make_shared<ContextualAction>(
                ContextualActionStyle::Destructive,
                *item == 301 ? "" : "Delete",
                [weak, item = *item](ContextualAction &, View &, ContextualAction::Completion done) {
                    const auto demo = weak.lock();
                    done(demo && demo->deleteItems({item}));
                }
            );
            if (*item != 300) {
                action->image = Image::systemNamed("trash");
            }
            return SwipeActionsConfiguration{{action}};
        };
        auto layout = std::make_shared<CollectionViewCompositionalLayout>(
            [header, actions](size_t index, const CollectionLayoutEnvironment &environment) {
                if (index == 3) {
                    return CollectionLayoutSection::list(actions, environment);
                }
                auto section = index == 0   ? featuredSection()
                               : index == 1 ? gridSection(environment)
                                            : listSection();
                section->setBoundarySupplementaryItems({header});
                return section;
            }
        );
        layout->registerDecorationView("background", [] {
            auto background = std::make_shared<CollectionReusableView>();
            background->setBackgroundColor(Color::secondarySystemBackground());
            background->layer()->setCornerRadius(18);
            return background;
        });
        collectionView_ = std::make_shared<CollectionView>(layout);
        collectionView_->setPreservesSuperviewLayoutMargins(true);
        collectionView_->setBackgroundColor(Color::systemBackground());
        collectionView_->setAllowsMultipleSelection(true);
        collectionView_->setDelegate(self);
        addSubview(collectionView_);

        CollectionView::CellRegistration<CardCell, int> cells(
            [](CardCell &cell, const IndexPath &indexPath, const int &item) {
                const float hue = static_cast<float>(item % 12) / 12;
                const Color color{0.35f + 0.5f * hue, 0.55f, 0.95f - 0.5f * hue, 1};
                switch (indexPath.section) {
                    case 0: {
                        constexpr GalleryWallpaper wallpapers[] = {
                            GalleryWallpaper::Waves,
                            GalleryWallpaper::CirclesBlue,
                            GalleryWallpaper::CirclesPink,
                            GalleryWallpaper::MiniPurple,
                        };
                        const auto wallpaper = wallpapers[static_cast<size_t>(item) % 4];
                        cell.configureFeatured(
                            "Featured " + std::to_string(item + 1) + " · " +
                                std::string(galleryWallpaperTitle(wallpaper)),
                            wallpaper
                        );
                        break;
                    }
                    case 1:
                        cell.configure(std::to_string(item - 99), color, 17);
                        break;
                    default:
                        cell.configure(
                            "Row " + std::to_string(item - 199), Color::tertiarySystemBackground(), 17
                        );
                        break;
                }
            }
        );
        CollectionView::SupplementaryRegistration<HeaderView> headers(
            CollectionElementKindSectionHeader,
            [](HeaderView &view, const std::string &, const IndexPath &indexPath) {
                const char *titles[] = {
                    "Featured (group paging, centered)", "Grid (pinned header, background)", "List"
                };
                view.configure(titles[std::min<size_t>(indexPath.section, 2)]);
            }
        );
        CollectionView::CellRegistration<CollectionViewListCell, int> rows(
            [](CollectionViewListCell &cell, const IndexPath &, const int &item) {
                auto content = cell.defaultContentConfiguration();
                content.text = "Message " + std::to_string(item - 299);
                if (item == 303) {
                    content.secondaryText = "Draft saved locally.\nLast edited yesterday.";
                }
                cell.setContentConfiguration(std::make_shared<ListContentConfiguration>(content));
            }
        );
        dataSource_ = DataSource::make(
            collectionView_,
            [cells, rows](CollectionView &view, const IndexPath &indexPath, const int &item)
                -> std::shared_ptr<CollectionViewCell> {
                if (indexPath.section == 3) {
                    return view.dequeueConfiguredReusableCell(rows, indexPath, item);
                }
                return view.dequeueConfiguredReusableCell(cells, indexPath, item);
            }
        );
        dataSource_->setSupplementaryViewProvider(
            [headers](CollectionView &view, const std::string &, const IndexPath &indexPath) {
                return view.dequeueConfiguredReusableSupplementary(headers, indexPath);
            }
        );
        DiffableDataSourceSnapshot<DemoSection, int> snapshot;
        snapshot.appendSections(
            {DemoSection::Featured, DemoSection::Grid, DemoSection::List, DemoSection::Actions}
        );
        for (int item = 0; item < 8; ++item) {
            snapshot.appendItems({item}, DemoSection::Featured);
        }
        for (int item = 100; item < 124; ++item) {
            snapshot.appendItems({item}, DemoSection::Grid);
        }
        for (int item = 200; item < 220; ++item) {
            snapshot.appendItems({item}, DemoSection::List);
        }
        snapshot.appendItems({300, 301, 302, 303}, DemoSection::Actions);
        dataSource_->apply(snapshot, false);
    }

    bool implementsContextMenuConfiguration() const override {
        return true;
    }

    std::shared_ptr<ContextMenuConfiguration> contextMenuConfigurationForItemsAtIndexPaths(
        CollectionView &, const std::vector<IndexPath> &paths, ipr::Point
    ) override {
        std::vector<int> items;
        for (const auto &path : paths) {
            if (path.section != 3) {
                return nullptr;
            }
            if (auto item = dataSource_->itemIdentifierForIndexPath(path)) {
                items.push_back(*item);
            }
        }
        if (items.empty()) {
            return nullptr;
        }
        const auto weak = std::weak_ptr(std::static_pointer_cast<CollectionViewDemo>(shared_from_this()));
        return ContextMenuConfiguration::create({}, [weak, items](const auto &) {
            auto action = Action::create("Delete", [weak, items](Action &) {
                if (auto demo = weak.lock()) {
                    demo->deleteItems(items);
                }
            });
            action->setAttributes(MenuElementAttributes::Destructive);
            return Menu::create({action});
        });
    }

    protected:
    void layoutSubviews() override {
        collectionView_->setFrame({0, 0, bounds().size.width, bounds().size.height});
    }

    private:
    bool deleteItems(const std::vector<int> &items) {
        auto snapshot = dataSource_->snapshot();
        if (!std::ranges::all_of(items, [&](int item) { return snapshot.indexOfItem(item).has_value(); })) {
            return false;
        }
        snapshot.deleteItems(items);
        dataSource_->apply(snapshot);
        return true;
    }

    std::shared_ptr<CollectionView> collectionView_;
    std::shared_ptr<DataSource> dataSource_;
};

} // namespace

std::shared_ptr<uiui::View> makeCollectionViewDemo() {
    auto view = std::make_shared<CollectionViewDemo>();
    view->configure();
    return view;
}
