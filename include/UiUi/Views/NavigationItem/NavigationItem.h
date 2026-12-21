//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once
#include "UiUi/Views/BarButtonItem/BarButtonItem.h"
#include <optional>

namespace uiui {
class NavigationBar;
enum class BackButtonDisplayMode { Default, Generic, Minimal };

// Whether an item shows a large title when its bar prefers large titles, as
// UINavigationItem.LargeTitleDisplayMode. Automatic follows the item below it. Inline draws the root
// item's title (or that of an item hiding its back button) in the bar's row in the large title style,
// without the large title below the row, unless the item has a title view; any other item takes it as
// Always. In a navigation controller the row shows the plain title once the content has scrolled 4 points
// past its edge.
enum class LargeTitleDisplayMode { Automatic, Always, Never, Inline };

class NavigationItem {
    public:
    explicit NavigationItem(std::string title = {});

    const std::string &title() const {
        return title_;
    }

    void setTitle(std::string title);

    const std::string &subtitle() const {
        return subtitle_;
    }

    void setSubtitle(std::string subtitle);

    LargeTitleDisplayMode largeTitleDisplayMode() const {
        return largeTitleDisplayMode_;
    }

    void setLargeTitleDisplayMode(LargeTitleDisplayMode mode);

    std::shared_ptr<View> titleView() const {
        return titleView_;
    }

    void setTitleView(std::shared_ptr<View> view);

    const std::optional<std::string> &backButtonTitle() const {
        return backButtonTitle_;
    }

    void setBackButtonTitle(std::optional<std::string> title);

    BackButtonDisplayMode backButtonDisplayMode() const {
        return backButtonDisplayMode_;
    }

    void setBackButtonDisplayMode(BackButtonDisplayMode mode);

    std::shared_ptr<BarButtonItem> backBarButtonItem() const {
        return backBarButtonItem_;
    }

    void setBackBarButtonItem(std::shared_ptr<BarButtonItem> item);

    bool hidesBackButton() const {
        return hidesBackButton_;
    }

    void setHidesBackButton(bool hidden);

    bool leftItemsSupplementBackButton() const {
        return leftItemsSupplementBackButton_;
    }

    void setLeftItemsSupplementBackButton(bool supplement);

    const std::vector<std::shared_ptr<BarButtonItem>> &leftBarButtonItems() const {
        return leftItems_;
    }

    // An equal array changes nothing; otherwise the bar showing the item as its top item updates its
    // content, animated through the same glass resolver as a navigation transition when `animated` is
    // true.
    void setLeftBarButtonItems(std::vector<std::shared_ptr<BarButtonItem>> items, bool animated = false);

    const std::vector<std::shared_ptr<BarButtonItem>> &rightBarButtonItems() const {
        return rightItems_;
    }

    void setRightBarButtonItems(std::vector<std::shared_ptr<BarButtonItem>> items, bool animated = false);

    void setLeftBarButtonItem(std::shared_ptr<BarButtonItem> item);

    void setRightBarButtonItem(std::shared_ptr<BarButtonItem> item);

    std::string resolvedBackButtonTitle() const;

    // The row title of this item in the back button's menu (_backButtonTitleAllowingGenericTitles:NO):
    // the back bar button item's title, else the back button title, else the item's title; the
    // display mode does not apply.
    std::string backMenuTitle() const;

    private:
    friend class NavigationBar;
    friend class NavigationBarContentView;
    friend class NavigationController;
    void observe(const std::shared_ptr<View> &view);

    void invalidate();

    void observeButtons();

    // How far the item's content has scrolled off the scroll edge, 0 at the edge and 1 four points past
    // it, as the navigation controller reports it. Zero until reported.
    double manualScrollEdgeAppearanceProgress() const {
        return manualScrollEdgeAppearanceProgress_;
    }

    // Clamps to [0, 1]. Whether the value changed; UIKit then tells its change observer, the bar, which
    // the navigation controller does here.
    bool setManualScrollEdgeAppearanceProgress(double progress);

    std::string title_;
    std::string subtitle_;
    std::shared_ptr<View> titleView_;
    std::optional<std::string> backButtonTitle_;
    std::shared_ptr<BarButtonItem> backBarButtonItem_;
    std::vector<std::shared_ptr<BarButtonItem>> leftItems_;
    std::vector<std::shared_ptr<BarButtonItem>> rightItems_;
    std::vector<std::weak_ptr<View>> observers_;
    BackButtonDisplayMode backButtonDisplayMode_ = BackButtonDisplayMode::Default;
    bool hidesBackButton_ = false;
    LargeTitleDisplayMode largeTitleDisplayMode_ = LargeTitleDisplayMode::Automatic;
    bool leftItemsSupplementBackButton_ = false;
    double manualScrollEdgeAppearanceProgress_ = 0;
};
} // namespace uiui
