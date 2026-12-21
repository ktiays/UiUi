//
//  Created by ktiays on 2026/9/23.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/NavigationItem/NavigationItem.h"
#include "UiUi/Views/NavigationBar/NavigationBar.h"
#include <algorithm>
#include <stdexcept>

namespace uiui {
NavigationItem::NavigationItem(std::string title) : title_(std::move(title)) {}

void NavigationItem::setTitle(std::string title) {
    title_ = std::move(title);

    invalidate();
}

void NavigationItem::setSubtitle(std::string subtitle) {
    if (subtitle == subtitle_) {
        return;
    }
    subtitle_ = std::move(subtitle);
    invalidate();
}

void NavigationItem::setLargeTitleDisplayMode(LargeTitleDisplayMode mode) {
    if (mode == largeTitleDisplayMode_) {
        return;
    }
    largeTitleDisplayMode_ = mode;
    invalidate();
}

void NavigationItem::setTitleView(std::shared_ptr<View> view) {
    titleView_ = std::move(view);

    invalidate();
}

void NavigationItem::setBackButtonTitle(std::optional<std::string> title) {
    backButtonTitle_ = std::move(title);

    invalidate();
}

void NavigationItem::setBackButtonDisplayMode(BackButtonDisplayMode mode) {
    backButtonDisplayMode_ = mode;
    invalidate();
}

void NavigationItem::setBackBarButtonItem(std::shared_ptr<BarButtonItem> item) {
    backBarButtonItem_ = std::move(item);

    observeButtons();

    invalidate();
}

void NavigationItem::setHidesBackButton(bool hidden) {
    hidesBackButton_ = hidden;
    invalidate();
}

void NavigationItem::setLeftItemsSupplementBackButton(bool supplement) {
    leftItemsSupplementBackButton_ = supplement;
    invalidate();
}

void NavigationItem::setLeftBarButtonItems(std::vector<std::shared_ptr<BarButtonItem>> items, bool animated) {
    for (const auto &item : items) {
        if (!item) {
            throw std::invalid_argument("A bar button item must not be null");
        }
    }
    if (leftItems_ == items) {
        return;
    }
    leftItems_ = std::move(items);

    observeButtons();

    // The change observer updates the bar's content.
    for (const auto &entry : observers_) {
        if (const auto bar = std::dynamic_pointer_cast<NavigationBar>(entry.lock())) {
            bar->navigationItemUpdatedLeftBarButtonItems(*this, animated);
        }
    }
    invalidate();
}

void NavigationItem::setRightBarButtonItems(
    std::vector<std::shared_ptr<BarButtonItem>> items, bool animated
) {
    for (const auto &item : items) {
        if (!item) {
            throw std::invalid_argument("A bar button item must not be null");
        }
    }
    if (rightItems_ == items) {
        return;
    }
    rightItems_ = std::move(items);

    observeButtons();

    // The change observer updates the bar's content.
    for (const auto &entry : observers_) {
        if (const auto bar = std::dynamic_pointer_cast<NavigationBar>(entry.lock())) {
            bar->navigationItemUpdatedRightBarButtonItems(*this, animated);
        }
    }
    invalidate();
}

void NavigationItem::setLeftBarButtonItem(std::shared_ptr<BarButtonItem> item) {
    setLeftBarButtonItems(
        item ? std::vector{std::move(item)} : std::vector<std::shared_ptr<BarButtonItem>>{}
    );
}

void NavigationItem::setRightBarButtonItem(std::shared_ptr<BarButtonItem> item) {
    setRightBarButtonItems(
        item ? std::vector{std::move(item)} : std::vector<std::shared_ptr<BarButtonItem>>{}
    );
}

std::string NavigationItem::resolvedBackButtonTitle() const {
    if (backBarButtonItem_) {
        return backBarButtonItem_->title();
    }
    if (backButtonDisplayMode_ == BackButtonDisplayMode::Default && backButtonTitle_) {
        return *backButtonTitle_;
    }
    return {};
}

std::string NavigationItem::backMenuTitle() const {
    if (backBarButtonItem_) {
        return backBarButtonItem_->title();
    }
    if (backButtonTitle_) {
        return *backButtonTitle_;
    }
    return title_;
}

void NavigationItem::observe(const std::shared_ptr<View> &view) {
    std::erase_if(observers_, [](const auto &entry) { return entry.expired(); });

    if (std::none_of(observers_.begin(), observers_.end(), [&](const auto &entry) {
            return entry.lock() == view;
        })) {
        observers_.push_back(view);
    }
    observeButtons();
}

void NavigationItem::observeButtons() {
    for (const auto &entry : observers_) {
        if (auto view = entry.lock()) {
            for (const auto &item : leftItems_) {
                item->observe(view);
            }
            for (const auto &item : rightItems_) {
                item->observe(view);
            }
            if (backBarButtonItem_) {
                backBarButtonItem_->observe(view);
            }
        }
    }
}

void NavigationItem::invalidate() {
    for (const auto &entry : observers_) {
        if (auto view = entry.lock()) {
            view->setNeedsLayout();
        }
    }
}

bool NavigationItem::setManualScrollEdgeAppearanceProgress(double progress) {
    progress = std::clamp(progress, 0.0, 1.0);
    if (progress == manualScrollEdgeAppearanceProgress_) {
        return false;
    }
    manualScrollEdgeAppearanceProgress_ = progress;
    return true;
}
} // namespace uiui
