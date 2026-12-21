//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Controllers/CollectionViewController/CollectionViewController.h"
#include "UiUi/Views/CollectionViewListCell/CollectionViewListCell.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

// One row of a gallery list page.
struct GalleryRow {
    enum class Style {
        // A title with a control, such as a switch, at the trailing edge.
        Value,
        // A view across the row between the cell's layout margins.
        Sample,
        // A full-bleed view filling the cell's bounds, clipped by the inset-grouped platter.
        Card,
        // A title that runs an action when the row is selected.
        Action
    };

    static GalleryRow value(std::string text, std::shared_ptr<uiui::View> control);

    // The sample is as tall as its sizeThatFits for the row's width, unless a height is given.
    static GalleryRow sample(std::shared_ptr<uiui::View> view, std::optional<double> height = std::nullopt);

    static GalleryRow card(std::shared_ptr<uiui::View> view, double height);

    static GalleryRow action(std::string text, std::function<void()> handler);

    Style style = Style::Sample;
    std::string text;
    std::shared_ptr<uiui::View> view;
    std::optional<double> height;
    std::function<void()> handler;
};

struct GallerySection {
    std::string header;
    std::vector<GalleryRow> rows;
    std::string footer;
};

// A component page laid out as an inset grouped list, as the settings-style pages of UIKit apps are:
// each section names a variant and its rows hold the components themselves.
class GalleryListPage final : public uiui::CollectionViewController {
    public:
    GalleryListPage(std::string title, std::vector<GallerySection> sections);

    const std::vector<GallerySection> &sections() const {
        return sections_;
    }

    size_t numberOfSections(uiui::CollectionView &collectionView) override;

    size_t numberOfItemsInSection(uiui::CollectionView &collectionView, size_t section) override;

    std::shared_ptr<uiui::CollectionViewCell>
    cellForItemAtIndexPath(uiui::CollectionView &collectionView, const uiui::IndexPath &indexPath) override;

    std::shared_ptr<uiui::CollectionReusableView> viewForSupplementaryElementOfKind(
        uiui::CollectionView &collectionView, const std::string &kind, const uiui::IndexPath &indexPath
    ) override;

    bool shouldHighlightItemAtIndexPath(
        uiui::CollectionView &collectionView, const uiui::IndexPath &indexPath
    ) override;

    void
    didSelectItemAtIndexPath(uiui::CollectionView &collectionView, const uiui::IndexPath &indexPath) override;

    private:
    const GalleryRow &row(const uiui::IndexPath &indexPath) const;

    std::vector<GallerySection> sections_;
    uiui::CollectionView::CellRegistration<uiui::CollectionViewListCell, const GalleryRow *> cells_;
    uiui::CollectionView::SupplementaryRegistration<uiui::CollectionViewListCell> headers_;
    uiui::CollectionView::SupplementaryRegistration<uiui::CollectionViewListCell> footers_;
};
