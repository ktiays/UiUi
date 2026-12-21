//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewListCell/Internal/AccessoryView.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include <algorithm>

namespace uiui::detail::list {
namespace {
using Kind = CellAccessory::Kind;

struct Symbol {
    const char *name;
    ImageSymbolWeight weight;
    ImageSymbolScale scale;
    Color color;
};

// Default symbols and colors for standard list accessories.
std::optional<Symbol> symbol(Kind kind) {
    switch (kind) {
        case Kind::DisclosureIndicator:
            return Symbol{
                "chevron.forward",
                ImageSymbolWeight::Semibold,
                ImageSymbolScale::Small,
                Color::tertiaryLabel()
            };
        case Kind::Checkmark:
            return Symbol{
                "checkmark", ImageSymbolWeight::Semibold, ImageSymbolScale::Medium, Color::tintColor()
            };
        case Kind::Detail:
            return Symbol{
                "info.circle", ImageSymbolWeight::Regular, ImageSymbolScale::Large, Color::tintColor()
            };
        case Kind::Delete:
            return Symbol{
                "minus.circle.fill", ImageSymbolWeight::Regular, ImageSymbolScale::Large, Color::systemRed()
            };
        case Kind::Insert:
            return Symbol{
                "plus.circle.fill", ImageSymbolWeight::Regular, ImageSymbolScale::Large, Color::systemGreen()
            };
        case Kind::Reorder:
            return Symbol{
                "line.3.horizontal",
                ImageSymbolWeight::Regular,
                ImageSymbolScale::Medium,
                Color::tertiaryLabel()
            };
        case Kind::Multiselect:
            return Symbol{
                "circle", ImageSymbolWeight::Regular, ImageSymbolScale::Large, Color::tertiaryLabel()
            };
        case Kind::OutlineDisclosure:
            return Symbol{
                "chevron.forward", ImageSymbolWeight::Semibold, ImageSymbolScale::Small, Color::tintColor()
            };
        case Kind::PopUpMenu:
            return Symbol{
                "chevron.up.chevron.down",
                ImageSymbolWeight::Semibold,
                ImageSymbolScale::Small,
                Color::secondaryLabel()
            };
        case Kind::Label:
        case Kind::CustomView:
            return std::nullopt;
    }
    return std::nullopt;
}
} // namespace

void AccessoryView::configure() {
    // A custom view, such as a switch, handles its own touches.
    setUserInteractionEnabled(bool(accessory_.action) || accessory_.kind() == Kind::CustomView);
    if (accessory_.kind() == Kind::CustomView) {
        if (accessory_.view) {
            addSubview(accessory_.view);
        }
    } else if (accessory_.kind() == Kind::Label) {
        label_ = std::make_shared<Label>();
        label_->setFont(Font::preferredFont(FontTextStyle::Body));
        label_->setAdjustsFontForContentSizeCategory(true);
        label_->setTextColor(accessory_.tintColor.value_or(Color::secondaryLabel()));
        label_->setText(accessory_.text);
        addSubview(label_);
    } else {
        image_ = std::make_shared<ImageView>();
        addSubview(image_);
        updateImage();
    }
    if (accessory_.action) {
        auto tap = std::make_shared<TapGestureRecognizer>();
        tap->addTarget(
            std::static_pointer_cast<AccessoryView>(shared_from_this()), &AccessoryView::performAction
        );
        addGestureRecognizer(tap);
    }
}

void AccessoryView::performAction() {
    const auto action = accessory_.action;
    if (action) {
        action();
    }
}

void AccessoryView::updateImage() {
    const auto system = symbol(accessory_.kind());
    if (!image_ || !system) {
        return;
    }
    const double size = Font::preferredFont(FontTextStyle::Body, traitCollection()).pointSize();
    // A forward chevron is a directional symbol: a right-to-left layout draws its backward variant
    // (the symbol's right-to-left glyph that UIImageView resolves with its layout direction trait).
    std::string name = system->name;
    if (name == "chevron.forward" &&
        effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft) {
        name = "chevron.backward";
    }
    image_->setImage(
        Image::systemNamed(name, ImageSymbolConfiguration::withPointSize(size, system->weight, system->scale))
    );
    image_->setTintColor(accessory_.tintColor.value_or(system->color));
    setNeedsLayout();
}

double AccessoryView::slotWidth(bool sidebar) const {
    // _layoutWidthForAccessory:withItemWidth:: a reserved width, the disclosure image's size, the item's
    // own width, or the standard width, UIFontMetrics' scale of 24 (28 in sidebars).
    const double item = sizeThatFits({0, 0}).width;
    if (accessory_.reservedLayoutWidth) {
        return *accessory_.reservedLayoutWidth;
    }
    switch (accessory_.kind()) {
        case Kind::DisclosureIndicator:
        case Kind::OutlineDisclosure:
        case Kind::PopUpMenu: {
            const auto size = sizeThatFits({0, 0});
            return std::max(size.width, size.height);
        }
        case Kind::Label:
        case Kind::CustomView:
            return item;
        default:
            return std::max(
                item, FontMetrics::defaultMetrics().scaledValue(sidebar ? 28 : 24, traitCollection())
            );
    }
}

ipr::Size AccessoryView::sizeThatFits(ipr::Size size) const {
    if (label_) {
        return label_->sizeThatFits({0, 0});
    }
    if (image_ && image_->image()) {
        return image_->image()->size();
    }
    if (accessory_.view) {
        return accessory_.view->sizeThatFits(size);
    }
    return {};
}

void AccessoryView::layoutSubviews() {
    View::layoutSubviews();
    const auto size = bounds().size;
    for (const std::shared_ptr<View> &view :
         {std::shared_ptr<View>(image_), std::shared_ptr<View>(label_), accessory_.view}) {
        if (view) {
            view->setFrame({0, 0, size.width, size.height});
        }
    }
}

void AccessoryView::traitCollectionDidChange(const TraitCollection &previous) {
    View::traitCollectionDidChange(previous);
    if (previous.preferredContentSizeCategory != traitCollection().preferredContentSizeCategory ||
        previous.layoutDirection != traitCollection().layoutDirection) {
        updateImage();
    }
}
} // namespace uiui::detail::list
