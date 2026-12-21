//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/CollectionViewListCell/CollectionViewListCell.h"
#include "Source/Views/CollectionViewListCell/Internal/AccessoryView.h"
#include "UiUi/Views/ListContent/ListContentView.h"
#include <algorithm>
#include <cmath>

namespace uiui {
namespace {
using Appearance = CollectionLayoutListAppearance;

// Spacing between neighboring list accessories.
constexpr double accessorySpacing = 8;
constexpr double leadingAccessorySpacing = 16;

bool isSidebar(Appearance appearance) {
    return appearance == Appearance::Sidebar || appearance == Appearance::SidebarPlain;
}
} // namespace

ListContentConfiguration CollectionViewListCell::defaultContentConfiguration() const {
    // The cell style of the list, or the header and footer styles of its appearance.
    const auto appearance = list_ ? list_->appearance : Appearance::Plain;
    const bool grouped = appearance == Appearance::Grouped || appearance == Appearance::InsetGrouped;
    if (list_ && list_->styledAsHeader) {
        return isSidebar(appearance) ? ListContentConfiguration::sidebarHeader()
               : grouped             ? ListContentConfiguration::groupedHeader()
                                     : ListContentConfiguration::plainHeader();
    }
    if (list_ && list_->styledAsFooter) {
        return grouped ? ListContentConfiguration::groupedFooter() : ListContentConfiguration::plainFooter();
    }
    return isSidebar(appearance) ? ListContentConfiguration::sidebarCell() : ListContentConfiguration::cell();
}

BackgroundConfiguration CollectionViewListCell::defaultBackgroundConfiguration() const {
    const auto appearance = list_ ? list_->appearance : Appearance::Plain;
    const bool headerOrFooter = list_ && (list_->styledAsHeader || list_->styledAsFooter);
    switch (appearance) {
        case Appearance::Plain:
        case Appearance::SidebarPlain:
            return headerOrFooter ? BackgroundConfiguration::listPlainHeaderFooter()
                                  : BackgroundConfiguration::listPlainCell();
        case Appearance::Grouped:
        case Appearance::InsetGrouped:
            return headerOrFooter ? BackgroundConfiguration::listGroupedHeaderFooter()
                                  : BackgroundConfiguration::listGroupedCell();
        case Appearance::Sidebar:
            return headerOrFooter ? BackgroundConfiguration::listSidebarHeader()
                                  : BackgroundConfiguration::listSidebarCell();
    }
    return BackgroundConfiguration::listPlainCell();
}

std::optional<BackgroundConfiguration> CollectionViewListCell::automaticBackgroundConfiguration() const {
    return defaultBackgroundConfiguration();
}

void CollectionViewListCell::setAccessories(std::vector<CellAccessory> accessories) {
    accessories_ = std::move(accessories);
    rebuildAccessories();
}

void CollectionViewListCell::setIndentationLevel(size_t level) {
    indentationLevel_ = level;
    setNeedsLayout();
}

void CollectionViewListCell::setIndentationWidth(double width) {
    indentationWidth_ = width;
    setNeedsLayout();
}

void CollectionViewListCell::rebuildAccessories() {
    for (const auto &slot : slots_) {
        slot.view->removeFromSuperview();
    }
    slots_.clear();
    for (const auto &accessory : accessories_) {
        auto view = std::make_shared<detail::list::AccessoryView>(accessory);
        addSubview(view);
        view->configure();
        view->setHidden(!accessory.isDisplayed(editing_));
        slots_.push_back({view, 0, accessory.placement == CellAccessoryPlacement::Leading});
    }
    setNeedsLayout();
}

void CollectionViewListCell::updateConfiguration(const CellConfigurationState &state) {
    CollectionViewCell::updateConfiguration(state);
    if (state.isEditing != editing_) {
        editing_ = state.isEditing;
        for (const auto &slot : slots_) {
            slot.view->setHidden(!slot.view->accessory().isDisplayed(editing_));
        }
        setNeedsLayout();
    }
}

void CollectionViewListCell::applyLayoutAttributes(const CollectionViewLayoutAttributes &attributes) {
    CollectionViewCell::applyLayoutAttributes(attributes);
    list_ = attributes.listAttributes();
    if (list_) {
        applyListLayoutMargins();
        // Sidebars indent by 20 points per level; other lists indent by 10.
        indentationWidth_ = list_->appearance == Appearance::Sidebar ? 20 : 10;
    }
    setNeedsUpdateConfiguration();
    setNeedsLayout();
}

bool CollectionViewListCell::reversesLayout() const {
    return effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
}

void CollectionViewListCell::applyListLayoutMargins() {
    // The list's margins are directional: leading is the right edge of a right-to-left cell.
    const auto &margins = list_->layoutMargins;
    const bool reverse = reversesLayout();
    setLayoutMargins(
        {margins.top,
         reverse ? margins.trailing : margins.leading,
         margins.bottom,
         reverse ? margins.leading : margins.trailing}
    );
}

void CollectionViewListCell::traitCollectionDidChange(const TraitCollection &previous) {
    CollectionViewCell::traitCollectionDidChange(previous);
    if (list_ && previous.layoutDirection != traitCollection().layoutDirection) {
        applyListLayoutMargins();
    }
}

std::pair<double, double> CollectionViewListCell::accessoryWidths() const {
    const bool sidebar = list_ && isSidebar(list_->appearance);
    double leading = 0;
    double trailing = 0;
    size_t leadingCount = 0;
    size_t trailingCount = 0;
    for (const auto &slot : slots_) {
        if (slot.view->isHidden()) {
            continue;
        }
        const double width = slot.view->slotWidth(sidebar);
        (slot.leading ? leading : trailing) += width;
        ++(slot.leading ? leadingCount : trailingCount);
    }
    const auto margins = layoutMargins();
    const double leadingMargin = reversesLayout() ? margins.right : margins.left;
    const double trailingMargin = reversesLayout() ? margins.left : margins.right;
    // The content ends where the first accessory's slot begins.
    if (leadingCount) {
        leading += leadingMargin + leadingAccessorySpacing * (leadingCount - 1);
    }
    if (trailingCount) {
        trailing += trailingMargin + accessorySpacing * (trailingCount - 1);
    }
    return {leading, trailing};
}

ipr::Size CollectionViewListCell::sizeThatFits(ipr::Size size) const {
    const double width = std::isfinite(size.width) && size.width > 0 ? size.width : bounds().size.width;
    const auto [leading, trailing] = accessoryWidths();
    const double indentation = indentationLevel_ * indentationWidth_;
    const double contentWidth = std::max(0.0, width - leading - trailing - indentation);
    double height = 0;
    if (const auto &content = contentViewIfLoaded()) {
        height = content->sizeThatFits({contentWidth, std::numeric_limits<double>::infinity()}).height;
    }
    for (const auto &slot : slots_) {
        if (!slot.view->isHidden()) {
            height = std::max(height, slot.view->sizeThatFits({0, 0}).height);
        }
    }
    return {width, height};
}

ipr::Rect CollectionViewListCell::separatorLayoutFrame() const {
    // _separatorInsetsFromPrimaryTextLayoutFrameWithDefaultInsets:: from the content's text to the
    // trailing margin.
    const auto size = bounds().size;
    const double scale = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
    const double hairline = 1 / scale;
    const bool reverse = reversesLayout();
    double left = layoutMargins().left;
    double right = layoutMargins().right;
    if (const auto content = std::dynamic_pointer_cast<ListContentView>(contentViewIfLoaded())) {
        const auto text = content->textLayoutFrame();
        const auto origin = content->center();
        const double textLeft = origin.x - content->bounds().size.width / 2 + text.origin.x;
        if (reverse) {
            right = size.width - textLeft - text.size.width;
        } else {
            left = textLeft;
        }
    }
    return {left, size.height - hairline, std::max(0.0, size.width - left - right), hairline};
}

void CollectionViewListCell::layoutSubviews() {
    CollectionViewCell::layoutSubviews();
    const auto size = bounds().size;
    const bool sidebar = list_ && isSidebar(list_->appearance);
    const auto [leading, trailing] = accessoryWidths();
    const double indentation = indentationLevel_ * indentationWidth_;
    const double scale = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
    const auto pixel = [scale](double value) { return std::round(value * scale) / scale; };
    // Frames are laid out from the leading edge and mirrored in a right-to-left cell.
    const bool reverse = reversesLayout();
    const auto mirrored = [&](ipr::Rect frame) {
        if (reverse) {
            frame.origin.x = size.width - frame.origin.x - frame.size.width;
        }
        return frame;
    };
    if (const auto &content = contentViewIfLoaded()) {
        content->setFrame(mirrored(
            {leading + indentation,
             0,
             std::max(0.0, size.width - leading - trailing - indentation),
             size.height}
        ));
    }
    // Accessories are centered in their slots, walking inward from the margins.
    const auto margins = layoutMargins();
    double trailingEdge = size.width - (reverse ? margins.left : margins.right);
    double leadingEdge = reverse ? margins.right : margins.left;
    for (auto slot = slots_.rbegin(); slot != slots_.rend(); ++slot) {
        if (slot->view->isHidden() || slot->leading) {
            continue;
        }
        const double width = slot->view->slotWidth(sidebar);
        const auto fitting = slot->view->sizeThatFits({0, 0});
        trailingEdge -= width;
        slot->view->setFrame(mirrored(
            {pixel(trailingEdge + (width - fitting.width) / 2),
             pixel((size.height - fitting.height) / 2),
             fitting.width,
             fitting.height}
        ));
        trailingEdge -= accessorySpacing;
    }
    for (const auto &slot : slots_) {
        if (slot.view->isHidden() || !slot.leading) {
            continue;
        }
        const double width = slot.view->slotWidth(sidebar);
        const auto fitting = slot.view->sizeThatFits({0, 0});
        slot.view->setFrame(mirrored(
            {pixel(leadingEdge + (width - fitting.width) / 2),
             pixel((size.height - fitting.height) / 2),
             fitting.width,
             fitting.height}
        ));
        leadingEdge += width + leadingAccessorySpacing;
    }
}

std::shared_ptr<CollectionViewLayoutAttributes>
CollectionViewListCell::preferredLayoutAttributesFittingAttributes(
    const std::shared_ptr<CollectionViewLayoutAttributes> &attributes
) {
    // The list lays out the separators from the insets the cell prefers: from its edges to its text and to
    // its trailing margin. The text's position does not depend on the row's height.
    auto preferred = CollectionViewCell::preferredLayoutAttributesFittingAttributes(attributes);
    if (!list_ || !preferred) {
        return preferred;
    }
    layoutIfNeeded();
    const auto guide = separatorLayoutFrame();
    const double left = guide.origin.x;
    const double right = std::max(0.0, bounds().size.width - guide.origin.x - guide.size.width);
    const DirectionalEdgeInsets insets = reversesLayout() ? DirectionalEdgeInsets{0, right, 0, left}
                                                          : DirectionalEdgeInsets{0, left, 0, right};
    const auto &current = preferred->listAttributes();
    if (current && current->preferredSeparatorInsets == insets) {
        return preferred;
    }
    if (preferred == attributes) {
        preferred = attributes->copy();
    }
    auto list =
        current ? std::make_shared<ListLayoutAttributes>(*current) : std::make_shared<ListLayoutAttributes>();
    list->preferredSeparatorInsets = insets;
    preferred->setListAttributes(std::move(list));
    return preferred;
}
} // namespace uiui
