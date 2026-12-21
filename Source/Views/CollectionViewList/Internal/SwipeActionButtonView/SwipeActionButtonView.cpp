//
//  Created by ktiays on 2026/12/5.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "Source/Views/CollectionViewList/Internal/SwipeActionButtonView/SwipeActionButtonView.h"
#include <algorithm>
#include <cmath>

namespace uiui::detail::list {
namespace {
Font footnote(TraitCollection traits, ContentSizeCategory maximum) {
    const auto font = Font::preferredFont(FontTextStyle::Footnote, traits);
    if (traits.preferredContentSizeCategory <= maximum) {
        return font;
    }
    traits.preferredContentSizeCategory = maximum;
    const double size = Font::preferredFont(FontTextStyle::Footnote, traits).pointSize();
    const auto resized = font.withSize(size);
    const double spacing = (font.lineHeight() + font.leading()) * size / font.pointSize();
    return Font(resized.typesetFont().withLeading(spacing - resized.lineHeight()));
}

std::shared_ptr<const Image> configuredImage(const std::shared_ptr<const Image> &image, double size) {
    if (!image || !image->isSymbolImage()) {
        return image;
    }
    const auto preferred =
        ImageSymbolConfiguration::withPointSize(size, ImageSymbolWeight::Regular, ImageSymbolScale::Medium);
    return image->withConfiguration(preferred.applying(*image->symbolConfiguration()));
}
} // namespace

void SwipeActionButtonView::configure(const ContextualAction &action) {
    layer()->setName("SwipeActionDynamicButtonView");
    image_ = action.image;
    content_ = action.title.empty() ? Content::Image : (image_ ? Content::ImageAndTitle : Content::Title);
    configuration_.style = ButtonConfiguration::Style::Filled;
    configuration_.foregroundColor = Color::white();
    configuration_.backgroundColor = action.backgroundColor.value_or(
        action.style() == ContextualActionStyle::Destructive ? Color::systemRed() : Color::systemGray()
    );
    configuration_.imagePadding = 4;
    button_ = std::make_shared<Button>();
    addSubview(button_);
    button_->titleLabel()->setNumberOfLines(0);
    button_->titleLabel()->setLineBreakMode(LineBreakMode::WordWrapping);
    button_->titleLabel()->setTextAlignment(TextAlignment::Center);
    caption_ = std::make_shared<Label>();
    caption_->setText(action.title);
    caption_->setTextColor(Color::secondaryLabel());
    caption_->setNumberOfLines(0);
    caption_->setTextAlignment(TextAlignment::Center);
    caption_->setLineBreakMode(LineBreakMode::WordWrapping);
    caption_->setUserInteractionEnabled(false);
    addSubview(caption_);
}

void SwipeActionButtonView::prepare(
    std::span<const std::shared_ptr<SwipeActionButtonView>> views, ipr::Size rowSize, double spacing
) {
    if (views.empty()) {
        return;
    }
    const auto type = views.front()->content_;
    const bool homogeneous =
        std::ranges::all_of(views, [type](const auto &view) { return view->content_ == type; });
    const bool fixedCorners =
        std::ranges::any_of(views, [](const auto &view) { return view->content_ == Content::Title; });
    const double height = std::floor(rowSize.height);
    const double availableHeight = std::max(0.0, height - 8);
    const double inlineHeight = std::min(availableHeight, fixedCorners ? 80.0 : 50.0);
    const double imageWidth = inlineHeight == 50 ? 50 : 60;
    const double gaps = spacing * (views.size() + 1);
    double totalInlineWidth = gaps;
    double uniformInlineWidth = 0;
    ipr::Size uniformCaption;
    for (const auto &view : views) {
        const auto &traits = view->traitCollection();
        auto &cfg = view->configuration_;
        const auto titleFont = footnote(traits, ContentSizeCategory::ExtraExtraLarge);
        view->caption_->setFont(titleFont);
        const auto measured = view->caption_->sizeThatFits({});
        uniformCaption.width = std::max(uniformCaption.width, measured.width);
        uniformCaption.height = std::max(uniformCaption.height, measured.height);
        // The group measures the preferred title font. The visible caption also limits its
        // environment to XL. A font already capped at XXL retains its assigned metrics.
        if (traits.preferredContentSizeCategory <= ContentSizeCategory::ExtraExtraLarge) {
            auto captionTraits = traits;
            captionTraits.preferredContentSizeCategory =
                std::min(traits.preferredContentSizeCategory, ContentSizeCategory::ExtraLarge);
            view->caption_->setFont(Font::preferredFont(FontTextStyle::Footnote, captionTraits));
        }
        view->captionSize_ = view->caption_->sizeThatFits({});
        cfg.titleFont = titleFont;
        cfg.fontSize = titleFont.pointSize();
        const int accessibilitySteps = std::max(
            0,
            static_cast<int>(traits.preferredContentSizeCategory) -
                static_cast<int>(ContentSizeCategory::ExtraExtraExtraLarge)
        );
        cfg.contentInsets.left = 12 + 2 * accessibilitySteps;
        cfg.contentInsets.right = cfg.contentInsets.left;
        cfg.title = view->content_ == Content::Image ? std::nullopt : std::optional(view->caption_->text());
        cfg.image = configuredImage(view->image_, 18);
        view->button_->setConfiguration(cfg);
        double width = cfg.title ? view->button_->sizeThatFits({}).width : (cfg.image ? imageWidth : 0);
        // The group's width comparison uses the single-precision measurements of its individual buttons.
        width = static_cast<float>(width);
        uniformInlineWidth = std::max(uniformInlineWidth, width);
        totalInlineWidth += width;
    }
    const bool canInline = totalInlineWidth <= rowSize.width;
    const bool canUseUniformWidth = gaps + uniformInlineWidth * views.size() <= rowSize.width;
    for (const auto &view : views) {
        auto &cfg = view->configuration_;
        view->captionHeight_ = uniformCaption.height;
        const double spaceAboveCaption = availableHeight - uniformCaption.height - 4;
        view->separateCaption_ = view->content_ == Content::ImageAndTitle && homogeneous && height >= 60 &&
                                 spaceAboveCaption >= 30;
        const bool inlineContent =
            !view->separateCaption_ &&
            (view->content_ == Content::Title ||
             (canInline && view->captionSize_.height <= std::min(availableHeight, 50.0)));
        if (view->separateCaption_ || !inlineContent) {
            cfg.title.reset();
        } else if (cfg.title) {
            cfg.image = configuredImage(
                view->image_,
                footnote(view->traitCollection(), ContentSizeCategory::AccessibilityMedium).pointSize()
            );
        }
        double uniformWidth = 0;
        if (view->separateCaption_) {
            view->buttonHeight_ = std::min(spaceAboveCaption, 50.0);
            view->groupHeight_ = view->buttonHeight_ + 4 + uniformCaption.height;
            const bool fullHeight = spaceAboveCaption >= 50;
            view->preferredWidth_ = std::max(view->captionSize_.width, fullHeight ? 50.0 : 60.0);
            view->minimumButtonWidth_ = fullHeight ? 50.0 : view->preferredWidth_;
            uniformWidth = uniformCaption.width;
        } else {
            view->buttonHeight_ =
                inlineContent ? inlineHeight : ((height < 58 || fixedCorners) ? availableHeight : 50.0);
            view->groupHeight_ = view->buttonHeight_;
            view->button_->setConfiguration(cfg);
            view->minimumButtonWidth_ =
                cfg.title ? view->button_->sizeThatFits({}).width : (view->buttonHeight_ == 50 ? 50 : 60);
            view->preferredWidth_ = view->minimumButtonWidth_;
            if (inlineContent && canUseUniformWidth) {
                uniformWidth = uniformInlineWidth;
            }
        }
        if (homogeneous && uniformWidth >= view->preferredWidth_ && uniformWidth <= 100) {
            view->preferredWidth_ = uniformWidth;
        }
        view->expandedInset_ = inlineContent ? 16 : 32;
        cfg.cornerRadius = fixedCorners ? std::min(view->buttonHeight_ / 2, 16.0) : view->buttonHeight_ / 2;
        view->caption_->setHidden(!view->separateCaption_);
        view->applyConfiguration();
        view->setNeedsLayout();
    }
}

void SwipeActionButtonView::setExpandedAlignment(ButtonHorizontalAlignment alignment) {
    if (alignment_ != alignment) {
        alignment_ = alignment;
        applyConfiguration();
    }
}

void SwipeActionButtonView::applyConfiguration() {
    auto cfg = configuration_;
    if (alignment_ != ButtonHorizontalAlignment::Center) {
        const bool rtl = effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
        const bool leading = (alignment_ == ButtonHorizontalAlignment::Left) != rtl;
        cfg.contentInsets = {0, leading ? expandedInset_ : 0, 0, leading ? 0 : expandedInset_};
    }
    button_->setConfiguration(std::move(cfg));
    button_->setContentHorizontalAlignment(alignment_);
    caption_->setAlpha(alignment_ == ButtonHorizontalAlignment::Center ? 1 : 0);
}

void SwipeActionButtonView::layoutSubviews() {
    View::layoutSubviews();
    const double wrapperWidth = std::floor(bounds().size.width);
    const double midY = std::floor(bounds().size.height) / 2;
    const double midX = wrapperWidth / 2;
    const double width = std::max(wrapperWidth, minimumButtonWidth_);
    button_->setBounds({0, 0, width, buttonHeight_});
    if (!separateCaption_) {
        button_->setCenter({midX, midY});
        return;
    }
    const double scale = traitCollection().displayScale > 0 ? traitCollection().displayScale : 1;
    const auto roundToPixel = [scale](double value) { return std::round(value * scale) / scale; };
    button_->setCenter({roundToPixel(midX), roundToPixel(midY + (buttonHeight_ - groupHeight_) / 2)});
    caption_->setBounds({0, 0, captionSize_.width, captionSize_.height});
    caption_->setCenter(
        {roundToPixel(midX), roundToPixel(midY + groupHeight_ / 2 - captionHeight_ + captionSize_.height / 2)}
    );
}
} // namespace uiui::detail::list
