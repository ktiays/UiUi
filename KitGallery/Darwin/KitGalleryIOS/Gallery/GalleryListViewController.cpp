//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryListViewController.h"
#include "KitGallery/Darwin/KitGallery/Gallery/GalleryScene.h"
#include "KitGallery/Darwin/KitGalleryIOS/Gallery/GalleryPages.h"
#include "UiUi/Images/Image.h"
#include "UiUi/Menus/Action/Action.h"
#include "UiUi/Menus/Menu/Menu.h"
#include "UiUi/Views/CollectionViewCompositionalLayout/CollectionViewCompositionalLayout.h"
#include "UiUi/Views/NavigationBar/NavigationBar.h"
#include "UiUi/Views/NavigationItem/NavigationItem.h"
#include <array>

using namespace uiui;

namespace {
std::shared_ptr<CollectionViewCompositionalLayout> makeCatalogListLayout(bool sidebar) {
    CollectionLayoutListConfiguration configuration(
        sidebar ? CollectionLayoutListAppearance::Sidebar : CollectionLayoutListAppearance::InsetGrouped
    );
    configuration.headerMode = CollectionLayoutListHeaderMode::Supplementary;
    return CollectionViewCompositionalLayout::list(configuration);
}

class GalleryNavigationController final : public NavigationController {
    public:
    explicit GalleryNavigationController(std::shared_ptr<const bool> autoHidesHomeIndicator)
        : autoHidesHomeIndicator_(std::move(autoHidesHomeIndicator)) {}

    bool prefersHomeIndicatorAutoHidden() const override {
        return autoHidesHomeIndicator_ && *autoHidesHomeIndicator_;
    }

    std::shared_ptr<ViewController> childForHomeIndicatorAutoHidden() const override {
        if (autoHidesHomeIndicator_ && *autoHidesHomeIndicator_) {
            return nullptr;
        }
        return NavigationController::childForHomeIndicatorAutoHidden();
    }

    private:
    std::shared_ptr<const bool> autoHidesHomeIndicator_;
};

class GallerySplitViewController final : public SplitViewController {
    public:
    explicit GallerySplitViewController(std::shared_ptr<const bool> autoHidesHomeIndicator)
        : autoHidesHomeIndicator_(std::move(autoHidesHomeIndicator)) {}

    bool prefersHomeIndicatorAutoHidden() const override {
        return autoHidesHomeIndicator_ && *autoHidesHomeIndicator_;
    }

    std::shared_ptr<ViewController> childForHomeIndicatorAutoHidden() const override {
        if (autoHidesHomeIndicator_ && *autoHidesHomeIndicator_) {
            return nullptr;
        }
        return SplitViewController::childForHomeIndicatorAutoHidden();
    }

    private:
    std::shared_ptr<const bool> autoHidesHomeIndicator_;
};
} // namespace

const std::vector<GalleryCatalogSection> &galleryCatalogSections() {
    static const std::vector<GalleryCatalogSection> sections = {
        {"Controls", {13, 2, 1, 7, 17, 18, 4, 19, 20}},
        {"Materials & Effects", {14, 3}},
        {"Bars & Presentation", {10, 0, 12, 21}},
        {"Content & Indicators", {8, 5, 15, 16}},
        {"Layout & Containers", {6, 9, 11}},
    };
    return sections;
}

std::string_view galleryComponentSymbolName(size_t component) {
    static constexpr std::array<std::string_view, 22> symbols = {
        "dock.rectangle",                    // 0: Tab Bar
        "rectangle.split.3x1",               // 1: Segmented Control
        "switch.2",                          // 2: Switch
        "drop.halffull",                     // 3: Liquid Lens
        "hand.tap",                          // 4: Control & Flex
        "photo",                             // 5: Image View
        "square.on.square",                  // 6: View
        "button.horizontal",                 // 7: Button
        "textformat",                        // 8: Text
        "arrow.up.and.down.text.horizontal", // 9: Scroll View
        "sidebar.left",                      // 10: Navigation
        "square.grid.2x2",                   // 11: Collection View
        "exclamationmark.triangle",          // 12: Alert
        "slider.horizontal.3",               // 13: Slider
        "sparkles",                          // 14: Visual Effect
        "chart.bar.fill",                    // 15: Progress View
        "progress.indicator",                // 16: Activity Indicator
        "plusminus",                         // 17: Stepper
        "ellipsis",                          // 18: Page Control
        "location.fill",                     // 19: Pointer
        "slider.horizontal.3",               // 20: Picker View
        "ellipsis",                          // 21: Context Menu
    };
    return component < symbols.size() ? symbols[component] : "square.on.square";
}

size_t galleryComponentAtIndexPath(const IndexPath &indexPath) {
    const auto &sections = galleryCatalogSections();
    return sections.at(indexPath.section).components.at(indexPath.item);
}

IndexPath galleryIndexPathForComponent(size_t component) {
    const auto &sections = galleryCatalogSections();
    for (size_t section = 0; section < sections.size(); ++section) {
        const auto &items = sections[section].components;
        for (size_t item = 0; item < items.size(); ++item) {
            if (items[item] == component) {
                return {section, item};
            }
        }
    }
    return {0, 0};
}

GalleryListViewController::GalleryListViewController()
    : CollectionViewController(makeCatalogListLayout(false)),
      cells_([this](CollectionViewListCell &cell, const IndexPath &, const size_t &component) {
          auto content = cell.defaultContentConfiguration();
          content.text = std::string(galleryComponentName(component));
          content.image = Image::systemNamed(galleryComponentSymbolName(component));
          content.imageProperties.reservedLayoutSize = {26, 0};
          cell.setContentConfiguration(std::make_shared<ListContentConfiguration>(content));
          cell.setAccessories(
              sidebarAppearance_ ? std::vector<CellAccessory>{}
                                 : std::vector<CellAccessory>{CellAccessory::disclosureIndicator()}
          );
      }),
      headers_(
          CollectionElementKindSectionHeader,
          [](CollectionViewListCell &cell, const std::string &, const IndexPath &indexPath) {
              auto content = cell.defaultContentConfiguration();
              content.text = std::string(galleryCatalogSections()[indexPath.section].title);
              cell.setContentConfiguration(std::make_shared<ListContentConfiguration>(content));
          }
      ),
      activeComponent_(galleryComponentAtIndexPath({0, 0})) {
    setTitle("KitGallery");
    setInstallsStandardGestureForInteractiveMovement(false);
}

size_t GalleryListViewController::numberOfSections(CollectionView &) {
    return galleryCatalogSections().size();
}

size_t GalleryListViewController::numberOfItemsInSection(CollectionView &, size_t section) {
    return galleryCatalogSections().at(section).components.size();
}

std::shared_ptr<CollectionViewCell> GalleryListViewController::cellForItemAtIndexPath(
    CollectionView &collectionView, const IndexPath &indexPath
) {
    return collectionView.dequeueConfiguredReusableCell(
        cells_, indexPath, galleryComponentAtIndexPath(indexPath)
    );
}

std::shared_ptr<CollectionReusableView> GalleryListViewController::viewForSupplementaryElementOfKind(
    CollectionView &collectionView, const std::string &, const IndexPath &indexPath
) {
    return collectionView.dequeueConfiguredReusableSupplementary(headers_, indexPath);
}

void GalleryListViewController::didSelectItemAtIndexPath(
    CollectionView &collectionView, const IndexPath &indexPath
) {
    const auto navigation = navigationController();
    if (!navigation || navigation->isTransitioning()) {
        if (!sidebarAppearance_) {
            collectionView.deselectItemAtIndexPath(indexPath, true);
        }
        return;
    }
    showComponent(galleryComponentAtIndexPath(indexPath), true);
}

void GalleryListViewController::setActiveComponent(size_t component) {
    if (component >= galleryComponentCount()) {
        return;
    }
    activeComponent_ = component;
    if (isViewLoaded() && sidebarAppearance_) {
        collectionView()->selectItemAtIndexPath(
            galleryIndexPathForComponent(activeComponent_), false, CollectionViewScrollPosition::None
        );
    }
}

void GalleryListViewController::showComponent(size_t component, bool animated) {
    if (component >= galleryComponentCount()) {
        return;
    }
    activeComponent_ = component;
    if (const auto split = splitViewController()) {
        showsChosenComponent_ = true;
        split->showDetailViewController(makeGalleryPage(component));
        if (isViewLoaded() && sidebarAppearance_) {
            collectionView()->selectItemAtIndexPath(
                galleryIndexPathForComponent(component), false, CollectionViewScrollPosition::None
            );
        }
    } else if (const auto navigation = navigationController()) {
        navigation->pushViewController(makeGalleryPage(component), animated);
    }
}

void GalleryListViewController::setShowsOptionsMenu(bool shows) {
    if (showsOptionsMenu_ == shows) {
        return;
    }
    showsOptionsMenu_ = shows;
    if (isViewLoaded()) {
        configureOptionsBarButtonItem();
    }
}

void GalleryListViewController::setAutoHidesHomeIndicator(bool autoHides) {
    if (*autoHidesHomeIndicator_ == autoHides) {
        return;
    }
    *autoHidesHomeIndicator_ = autoHides;
    if (optionsItem_) {
        optionsItem_->setMenu(makeOptionsMenu());
    }
    setNeedsUpdateOfHomeIndicatorAutoHidden();
}

bool GalleryListViewController::prefersHomeIndicatorAutoHidden() const {
    return *autoHidesHomeIndicator_;
}

SplitViewController::Column GalleryListViewController::topColumnForCollapsingToProposedTopColumn(
    SplitViewController &, SplitViewController::Column proposed
) {
    return showsChosenComponent_ ? proposed : SplitViewController::Column::Primary;
}

void GalleryListViewController::viewDidLoad() {
    CollectionViewController::viewDidLoad();
    configureOptionsBarButtonItem();
    applyAppearanceIfNeeded(true);
}

void GalleryListViewController::viewWillAppear(bool animated) {
    CollectionViewController::viewWillAppear(animated);
    if (sidebarAppearance_) {
        collectionView()->selectItemAtIndexPath(
            galleryIndexPathForComponent(activeComponent_), false, CollectionViewScrollPosition::None
        );
    }
}

void GalleryListViewController::traitCollectionDidChange(const TraitCollection &previous) {
    CollectionViewController::traitCollectionDidChange(previous);
    if (previous.splitViewControllerContext != traitCollection().splitViewControllerContext) {
        applyAppearanceIfNeeded(false);
    }
}

bool GalleryListViewController::prefersSidebar() const {
    return traitCollection().splitViewControllerContext == SplitViewControllerContext::Primary;
}

void GalleryListViewController::applyAppearanceIfNeeded(bool force) {
    const bool sidebar = prefersSidebar();
    if (!force && sidebar == sidebarAppearance_) {
        return;
    }
    sidebarAppearance_ = sidebar;
    setClearsSelectionOnViewWillAppear(!sidebar);
    if (!isViewLoaded()) {
        return;
    }
    auto cv = collectionView();
    cv->setCollectionViewLayout(makeCatalogListLayout(sidebar), false);
    cv->reloadData();
    if (sidebar) {
        cv->selectItemAtIndexPath(
            galleryIndexPathForComponent(activeComponent_), false, CollectionViewScrollPosition::None
        );
    } else {
        cv->selectItemAtIndexPath(std::nullopt, false, CollectionViewScrollPosition::None);
    }
}

void GalleryListViewController::configureOptionsBarButtonItem() {
    if (!showsOptionsMenu_) {
        optionsItem_.reset();
        navigationItem()->setRightBarButtonItem(nullptr);
        return;
    }
    if (optionsItem_) {
        return;
    }
    optionsItem_ = std::make_shared<BarButtonItem>();
    optionsItem_->setIdentifier("gallery.options");
    if (auto image = Image::systemNamed(
            "ellipsis",
            ImageSymbolConfiguration::withPointSize(17, ImageSymbolWeight::Medium, ImageSymbolScale::Large)
        )) {
        optionsItem_->setImage(std::move(image));
    } else {
        optionsItem_->setTitle("Options");
    }
    optionsItem_->setMenu(makeOptionsMenu());
    navigationItem()->setRightBarButtonItem(optionsItem_);
}

std::shared_ptr<Menu> GalleryListViewController::makeOptionsMenu() {
    const auto weak = std::weak_ptr(std::static_pointer_cast<GalleryListViewController>(shared_from_this()));
    auto toggle = Action::create(
        "Auto-Hide Home Indicator",
        Image::systemNamed("dock.rectangle"),
        "gallery.autoHideHomeIndicator",
        [weak](Action &performed) {
            if (const auto self = weak.lock()) {
                const bool enabled = !self->autoHidesHomeIndicator();
                performed.setState(enabled ? MenuElementState::On : MenuElementState::Off);
                self->setAutoHidesHomeIndicator(enabled);
            }
        }
    );
    toggle->setState(*autoHidesHomeIndicator_ ? MenuElementState::On : MenuElementState::Off);
    return Menu::create("", nullptr, "gallery.options.menu", MenuOptions::None, {toggle});
}

std::shared_ptr<NavigationController>
makeGalleryNavigationController(std::optional<size_t> initialComponent) {
    auto list = std::make_shared<GalleryListViewController>();
    auto navigation = std::make_shared<GalleryNavigationController>(list->autoHidesHomeIndicatorState());
    navigation->navigationBar()->setPrefersLargeTitles(true);
    navigation->setViewControllers({list});
    if (initialComponent) {
        list->showComponent(*initialComponent, false);
    }
    return navigation;
}

std::shared_ptr<SplitViewController> makeGallerySplitViewController(std::optional<size_t> initialComponent) {
    const size_t first = initialComponent.value_or(galleryComponentAtIndexPath({0, 0}));
    auto list = std::make_shared<GalleryListViewController>();
    list->setShowsOptionsMenu(true);
    list->setActiveComponent(first);
    auto navigation = std::make_shared<NavigationController>();
    navigation->navigationBar()->setPrefersLargeTitles(true);
    navigation->setViewControllers({list});
    auto split = std::make_shared<GallerySplitViewController>(list->autoHidesHomeIndicatorState());
    split->setViewController(navigation, SplitViewController::Column::Primary);
    split->setViewController(makeGalleryPage(first), SplitViewController::Column::Secondary);
    split->setDelegate(list);
    if (initialComponent) {
        list->showComponent(*initialComponent, false);
    }
    return split;
}
