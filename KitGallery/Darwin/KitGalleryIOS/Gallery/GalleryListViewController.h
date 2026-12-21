//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/CollectionViewController/CollectionViewController.h"
#include "UiUi/Controllers/NavigationController/NavigationController.h"
#include "UiUi/Controllers/SplitViewController/SplitViewController.h"
#include "UiUi/Views/BarButtonItem/BarButtonItem.h"
#include "UiUi/Views/CollectionViewListCell/CollectionViewListCell.h"
#include <optional>
#include <string_view>
#include <vector>

struct GalleryCatalogSection {
    std::string_view title;
    std::vector<size_t> components;
};

const std::vector<GalleryCatalogSection> &galleryCatalogSections();

std::string_view galleryComponentSymbolName(size_t component);

size_t galleryComponentAtIndexPath(const uiui::IndexPath &indexPath);

uiui::IndexPath galleryIndexPathForComponent(size_t component);

// The component catalog: an iPadOS sidebar in an expanded split view, or an inset grouped list when
// collapsed. Selecting a row shows the component's page in the secondary column or pushed on the stack.
class GalleryListViewController final : public uiui::CollectionViewController,
                                        public uiui::SplitViewController::Delegate {
    public:
    GalleryListViewController();

    size_t numberOfSections(uiui::CollectionView &collectionView) override;

    size_t numberOfItemsInSection(uiui::CollectionView &collectionView, size_t section) override;

    std::shared_ptr<uiui::CollectionViewCell>
    cellForItemAtIndexPath(uiui::CollectionView &collectionView, const uiui::IndexPath &indexPath) override;

    std::shared_ptr<uiui::CollectionReusableView> viewForSupplementaryElementOfKind(
        uiui::CollectionView &collectionView, const std::string &kind, const uiui::IndexPath &indexPath
    ) override;

    void
    didSelectItemAtIndexPath(uiui::CollectionView &collectionView, const uiui::IndexPath &indexPath) override;

    void setActiveComponent(size_t component);

    size_t activeComponent() const {
        return activeComponent_;
    }

    bool isSidebarAppearance() const {
        return sidebarAppearance_;
    }

    void showComponent(size_t component, bool animated);

    bool showsOptionsMenu() const {
        return showsOptionsMenu_;
    }

    void setShowsOptionsMenu(bool shows);

    bool autoHidesHomeIndicator() const {
        return *autoHidesHomeIndicator_;
    }

    void setAutoHidesHomeIndicator(bool autoHides);

    bool prefersHomeIndicatorAutoHidden() const override;

    std::shared_ptr<const bool> autoHidesHomeIndicatorState() const {
        return autoHidesHomeIndicator_;
    }

    // A collapsing split view shows the list until a component has been chosen.
    uiui::SplitViewController::Column topColumnForCollapsingToProposedTopColumn(
        uiui::SplitViewController &split, uiui::SplitViewController::Column proposed
    ) override;

    protected:
    void viewDidLoad() override;

    void viewWillAppear(bool animated) override;

    void traitCollectionDidChange(const uiui::TraitCollection &previous) override;

    private:
    bool prefersSidebar() const;

    void applyAppearanceIfNeeded(bool force);

    void configureOptionsBarButtonItem();

    std::shared_ptr<uiui::Menu> makeOptionsMenu();

    uiui::CollectionView::CellRegistration<uiui::CollectionViewListCell, size_t> cells_;
    uiui::CollectionView::SupplementaryRegistration<uiui::CollectionViewListCell> headers_;
    std::shared_ptr<bool> autoHidesHomeIndicator_ = std::make_shared<bool>(false);
    std::shared_ptr<uiui::BarButtonItem> optionsItem_;
    size_t activeComponent_ = 0;
    bool showsOptionsMenu_ = false;
    bool sidebarAppearance_ = false;
    bool showsChosenComponent_ = false;
};

// The iOS gallery: a navigation stack rooted at the component list, optionally showing one
// component's page on top of it. The phone scenes the performance scripts replay.
std::shared_ptr<uiui::NavigationController>
makeGalleryNavigationController(std::optional<size_t> initialComponent = std::nullopt);

// The gallery as an iPad app: a split view with the component list in its sidebar and a component's
// page beside it, `initialComponent` or the first one. Horizontally compact, it collapses to the list's
// navigation stack, showing `initialComponent` on top of the list when one is given.
std::shared_ptr<uiui::SplitViewController>
makeGallerySplitViewController(std::optional<size_t> initialComponent = std::nullopt);
