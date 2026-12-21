//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/ListContent/ListContentView.h"
#include <algorithm>
#include <cmath>

namespace uiui {
ListContentView::ListContentView(ListContentConfiguration configuration)
    : configuration_(std::move(configuration)) {
    setUserInteractionEnabled(false);
}

std::shared_ptr<const ContentConfiguration> ListContentView::configuration() const {
    return std::make_shared<ListContentConfiguration>(configuration_);
}

void ListContentView::setConfiguration(std::shared_ptr<const ContentConfiguration> configuration) {
    if (const auto list = std::dynamic_pointer_cast<const ListContentConfiguration>(configuration)) {
        configuration_ = *list;
        applyConfiguration();
    }
}

bool ListContentView::supportsConfiguration(const ContentConfiguration &configuration) const {
    return dynamic_cast<const ListContentConfiguration *>(&configuration) != nullptr;
}

namespace {
void applyText(
    const std::shared_ptr<Label> &label,
    const std::optional<std::string> &text,
    const std::optional<AttributedString> &attributedText,
    const ListContentTextProperties &properties
) {
    label->setFont(properties.font);
    label->setAdjustsFontForContentSizeCategory(true);
    label->setTextColor(properties.color);
    label->setTextAlignment(properties.alignment);
    label->setLineBreakMode(properties.lineBreakMode);
    label->setNumberOfLines(properties.numberOfLines);
    label->setAdjustsFontSizeToFitWidth(properties.adjustsFontSizeToFitWidth);
    label->setMinimumScaleFactor(properties.minimumScaleFactor);
    if (attributedText) {
        label->setAttributedText(*attributedText);
    } else {
        label->setText(text.value_or(std::string()));
    }
    label->setHidden(label->text().empty());
}
} // namespace

void ListContentView::applyConfiguration() {
    if (!textLabel_) {
        imageView_ = std::make_shared<ImageView>();
        textLabel_ = std::make_shared<Label>();
        secondaryTextLabel_ = std::make_shared<Label>();
        addSubview(imageView_);
        addSubview(textLabel_);
        addSubview(secondaryTextLabel_);
    }
    applyText(textLabel_, configuration_.text, configuration_.attributedText, configuration_.textProperties);
    applyText(
        secondaryTextLabel_,
        configuration_.secondaryText,
        configuration_.secondaryAttributedText,
        configuration_.secondaryTextProperties
    );
    auto image = configuration_.image;
    if (image && image->isSymbolImage()) {
        // A symbol takes the body text style's size at the large scale unless configured.
        auto symbol = ImageSymbolConfiguration::withPointSize(
            Font::preferredFont(FontTextStyle::Body, traitCollection()).pointSize(),
            ImageSymbolWeight::Unspecified,
            ImageSymbolScale::Large
        );
        if (configuration_.imageProperties.preferredSymbolConfiguration) {
            symbol = symbol.applying(*configuration_.imageProperties.preferredSymbolConfiguration);
        }
        image = image->applyingSymbolConfiguration(symbol);
    }
    imageView_->setImage(image);
    imageView_->setTintColor(configuration_.imageProperties.tintColor.value_or(Color::tintColor()));
    imageView_->layer()->setCornerRadius(configuration_.imageProperties.cornerRadius);
    imageView_->setClipsToBounds(configuration_.imageProperties.cornerRadius > 0);
    imageView_->setHidden(!image);
    setNeedsLayout();
}

EdgeInsets ListContentView::effectiveMargins() const {
    // The configuration's margins, at least the superview's on the preserved axes.
    // Directional margins resolve with the effective layout direction, as UIView's
    // directionalLayoutMargins do.
    const auto &own = configuration_.directionalLayoutMargins;
    const bool reverse = effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    EdgeInsets margins{
        own.top, reverse ? own.trailing : own.leading, own.bottom, reverse ? own.leading : own.trailing
    };
    const auto parent = superview();
    if (!parent) {
        return margins;
    }
    const auto inherited = parent->layoutMargins();
    const auto frame = bounds().size;
    const auto position = center();
    const double x = position.x - frame.width / 2;
    const double y = position.y - frame.height / 2;
    const auto container = parent->bounds().size;
    if (contains(configuration_.axesPreservingSuperviewLayoutMargins, Axis::Horizontal)) {
        margins.left = std::max(margins.left, inherited.left - x);
        margins.right = std::max(margins.right, inherited.right - (container.width - x - frame.width));
    }
    if (contains(configuration_.axesPreservingSuperviewLayoutMargins, Axis::Vertical)) {
        margins.top = std::max(margins.top, inherited.top - y);
        margins.bottom = std::max(margins.bottom, inherited.bottom - (container.height - y - frame.height));
    }
    return margins;
}

ListContentView::Layout
ListContentView::computeLayout(double width, double proposedHeight, bool place) const {
    Layout layout;
    if (!textLabel_) {
        return layout;
    }
    // The content is placed from its leading edge (UIListContentView's leading constraints) and
    // mirrored when the layout runs right to left.
    const bool reverse = effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    auto margins = effectiveMargins();
    if (reverse) {
        std::swap(margins.left, margins.right);
    }
    const double scale = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
    const auto pixel = [scale](double value) { return std::round(value * scale) / scale; };
    const double available = std::max(0.0, width - margins.left - margins.right);
    const auto &properties = configuration_.imageProperties;
    ipr::Size imageSize;
    ipr::Size slot;
    const auto &image = imageView_->image();
    if (image) {
        imageSize = image->size();
        const auto limit = properties.maximumSize;
        double factor = 1;
        if (limit.width > 0 && imageSize.width > limit.width) {
            factor = std::min(factor, limit.width / imageSize.width);
        }
        if (limit.height > 0 && imageSize.height > limit.height) {
            factor = std::min(factor, limit.height / imageSize.height);
        }
        imageSize = {imageSize.width * factor, imageSize.height * factor};
        slot = {
            std::max(imageSize.width, properties.reservedLayoutSize.width),
            std::max(imageSize.height, properties.reservedLayoutSize.height)
        };
    }
    const double textAvailable =
        std::max(0.0, image ? available - slot.width - configuration_.imageToTextPadding : available);
    const bool hasText = !textLabel_->isHidden();
    const bool hasSecondary = !secondaryTextLabel_->isHidden();
    ipr::Size text = hasText ? textLabel_->sizeThatFits({textAvailable, 0}) : ipr::Size{};
    text.width = std::min(text.width, textAvailable);
    if (hasText && configuration_.textProperties.alignment != TextAlignment::Natural) {
        text.width = textAvailable;
    }
    const auto singleLine = [](const Label &label, double height) {
        return height <= label.font().lineHeight() + std::max(0.0, label.font().leading()) + 0.5;
    };
    ipr::Size secondary;
    bool sideBySide = false;
    if (hasSecondary && configuration_.prefersSideBySideTextAndSecondaryText && hasText &&
        singleLine(*textLabel_, text.height)) {
        const double remaining =
            textAvailable - text.width - configuration_.textToSecondaryTextHorizontalPadding;
        if (remaining >= 0) {
            secondary = secondaryTextLabel_->sizeThatFits({remaining, 0});
            sideBySide = secondary.width <= remaining && singleLine(*secondaryTextLabel_, secondary.height);
        }
    }
    if (sideBySide) {
        layout.block = {
            text.width + configuration_.textToSecondaryTextHorizontalPadding + secondary.width,
            std::max(text.height, secondary.height)
        };
    } else {
        if (hasSecondary) {
            secondary = secondaryTextLabel_->sizeThatFits({textAvailable, 0});
            secondary.width = std::min(secondary.width, textAvailable);
            if (configuration_.secondaryTextProperties.alignment != TextAlignment::Natural) {
                secondary.width = textAvailable;
            }
        }
        const double padding =
            hasText && hasSecondary ? configuration_.textToSecondaryTextVerticalPadding : 0;
        layout.block = {std::max(text.width, secondary.width), text.height + padding + secondary.height};
    }
    const double vertical = margins.top + margins.bottom;
    layout.height = std::max(vertical + layout.block.height, vertical + slot.height);
    if (configuration_.enforcesMinimumHeight()) {
        layout.height = std::max(layout.height, configuration_.minimumHeight(traitCollection()));
    }
    if (!place) {
        return layout;
    }
    const double height = proposedHeight;
    if (image) {
        layout.image = {
            pixel(margins.left + (slot.width - imageSize.width) / 2),
            pixel((height - imageSize.height) / 2),
            imageSize.width,
            imageSize.height
        };
    }
    const double textX = margins.left + (image ? slot.width + configuration_.imageToTextPadding : 0);
    const double blockY = margins.top + pixel((height - vertical - layout.block.height) / 2);
    if (sideBySide) {
        // The first baselines line up: the label whose baseline sits higher moves down.
        const double textBaseline = textLabel_->font().ascender();
        const double secondaryBaseline = secondaryTextLabel_->font().ascender();
        layout.text = {
            textX, pixel(blockY + std::max(0.0, secondaryBaseline - textBaseline)), text.width, text.height
        };
        layout.secondaryText = {
            width - margins.right - secondary.width,
            pixel(blockY + std::max(0.0, textBaseline - secondaryBaseline)),
            secondary.width,
            secondary.height
        };
    } else {
        layout.text = {textX, blockY, text.width, text.height};
        const double padding =
            hasText && hasSecondary ? configuration_.textToSecondaryTextVerticalPadding : 0;
        layout.secondaryText = {textX, blockY + text.height + padding, secondary.width, secondary.height};
    }
    if (reverse) {
        for (auto *frame : {&layout.image, &layout.text, &layout.secondaryText}) {
            frame->origin.x = width - frame->origin.x - frame->size.width;
        }
    }
    return layout;
}

ipr::Size ListContentView::sizeThatFits(ipr::Size size) const {
    const double width = std::isfinite(size.width) && size.width > 0 ? size.width : bounds().size.width;
    return {width, computeLayout(width, 0, false).height};
}

ipr::Rect ListContentView::textLayoutFrame() const {
    if (!textLabel_) {
        return {};
    }
    const auto size = textLabel_->bounds().size;
    const auto position = textLabel_->center();
    return {position.x - size.width / 2, position.y - size.height / 2, size.width, size.height};
}

void ListContentView::layoutSubviews() {
    View::layoutSubviews();
    const auto size = bounds().size;
    const auto layout = computeLayout(size.width, size.height, true);
    if (!textLabel_) {
        return;
    }
    imageView_->setFrame(layout.image);
    textLabel_->setFrame(layout.text);
    secondaryTextLabel_->setFrame(layout.secondaryText);
}
} // namespace uiui
