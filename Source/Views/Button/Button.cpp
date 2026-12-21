//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Views/Button/Button.h"
#include "UiUi/Configuration/BehaviorSettings/BehaviorSettings.h"
#include "UiUi/Gestures/TapGestureRecognizer/TapGestureRecognizer.h"
#include "UiUi/Interactions/PointerInteraction/PointerInteraction.h"
#include "Source/Views/Button/Internal/Text.h"
#include "Source/Views/Button/Internal/ContentTransition.h"
#include "Scene/ImageContent.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace uiui {
namespace {
uint64_t contentKey(ControlState state) {
    auto value = static_cast<uint64_t>(state);
    constexpr auto highlightedBit = static_cast<uint64_t>(ControlState::Highlighted);
    constexpr auto disabledBit = static_cast<uint64_t>(ControlState::Disabled);
    if ((value & highlightedBit) != 0 && (value & disabledBit) != 0) {
        value &= ~disabledBit;
    }
    return value;
}

ipr::Rect inset(ipr::Rect rect, ButtonInsets insets) {
    return {
        rect.origin.x + insets.left,
        rect.origin.y + insets.top,
        std::max(0.0, rect.size.width - insets.left - insets.right),
        std::max(0.0, rect.size.height - insets.top - insets.bottom)
    };
}

void validate(ButtonInsets insets) {
    if (!std::isfinite(insets.top) || !std::isfinite(insets.left) || !std::isfinite(insets.bottom) ||
        !std::isfinite(insets.right)) {
        throw std::invalid_argument("Button insets must be finite");
    }
}

// A title's size rounded up to display pixels.
ipr::Size textSize(
    const std::optional<std::string> &text,
    double fontSize,
    FontWeight weight,
    double scale,
    size_t lines = 1,
    const std::optional<Font> &font = std::nullopt
) {
    if (!text || text->empty()) {
        return {};
    }
    const auto size = detail::button::measureText(*text, fontSize, weight, lines, font);
    const double pixel = scale > 0 ? scale : 1;
    return {std::ceil(size.width * pixel) / pixel, std::ceil(size.height * pixel) / pixel};
}

// UIFloorToViewScale.
double floorToViewScale(double value, double scale) {
    return scale > 0 ? std::floor(value * scale) / scale : std::floor(value);
}

ButtonTitleAlignment resolvedTitleAlignment(
    const ButtonConfiguration &configuration, bool hasTitle, bool hasSubtitle, bool hasImage
) {
    if (!hasTitle && !hasSubtitle) {
        return ButtonTitleAlignment::Automatic;
    }
    if (configuration.titleAlignment != ButtonTitleAlignment::Automatic) {
        return hasTitle && hasSubtitle ? configuration.titleAlignment : ButtonTitleAlignment::Automatic;
    }
    if (!(hasTitle && hasSubtitle) || !hasImage) {
        return ButtonTitleAlignment::Automatic;
    }
    switch (configuration.imagePlacement) {
        case ButtonImagePlacement::Leading:
            return ButtonTitleAlignment::Leading;
        case ButtonImagePlacement::Trailing:
            return ButtonTitleAlignment::Trailing;
        case ButtonImagePlacement::Top:
        case ButtonImagePlacement::Bottom:
            return ButtonTitleAlignment::Center;
    }
    return ButtonTitleAlignment::Automatic;
}

std::shared_ptr<Label> makeTextLabel() {
    auto label = std::make_shared<Label>();
    label->setUserInteractionEnabled(false);
    label->setLineBreakMode(LineBreakMode::TruncatingTail);
    return label;
}

// Shows the text in the label and draws it at once, so a transition can start from the result.
void updateTextLabel(Label &label, const std::optional<std::string> &text, Font font, ipr::Color color) {
    label.setFont(std::move(font));
    label.setTextColor(Color(color));
    label.setText(text.value_or(std::string{}));
    // The layer may still show an interrupted transition's blend.
    label.setNeedsDisplay();
    label.layoutIfNeeded();
}

// The pixels the label shows. A configuration transition cross-dissolves the label's layer
// content, as a fade transition on UILabel's layer does, and the label draws the target again when
// its text or geometry next changes.
std::shared_ptr<const Image> labelContentImage(const Label &label) {
    const auto content = std::dynamic_pointer_cast<ipr::ImageContent>(label.layer()->content());
    return content ? Image::fromSource(content->source(), content->scale()) : nullptr;
}

void setLabelContentImage(Label &label, const std::shared_ptr<const Image> &image) {
    label.layer()->setContent(image ? image->makeContent() : nullptr);
}

bool includes(ControlEvent events, ControlEvent event) {
    return (static_cast<uint32_t>(events) & static_cast<uint32_t>(event)) != 0;
}

bool isDark(const TraitCollection &traits) {
    return traits.userInterfaceStyle == UserInterfaceStyle::Dark;
}

// The configuration style's foreground when the configuration sets none.
Color styleForegroundColor(ButtonConfiguration::Style style, const Color &tint) {
    switch (style) {
        case ButtonConfiguration::Style::Filled:
            return Color::white();
        case ButtonConfiguration::Style::Gray:
            return Color::label();
        default:
            return tint;
    }
}

// Neutral disabled foreground color for system buttons across light/dark and contrast modes.
Color systemDisabledColor() {
    static const Color color = Color::dynamic([](const TraitCollection &traits) {
        const bool high = traits.accessibilityContrast == AccessibilityContrast::High;
        if (isDark(traits)) {
            return Color::withWhite(high ? 0.686f : 0.550f, 0.35f);
        }
        return Color::withWhite(high ? 0.449f : 0.524f, 0.45f);
    });
    return color;
}

// Dark-appearance highlights draw white over the color with `amount` opacity.
ipr::Color overlayingWhite(ipr::Color color, float amount) {
    const float alpha = color.alpha + amount * (1 - color.alpha);
    if (alpha <= 0) {
        return color;
    }
    const auto channel = [&](float value) { return (value * color.alpha * (1 - amount) + amount) / alpha; };
    return {channel(color.red), channel(color.green), channel(color.blue), alpha};
}
} // namespace

struct Button::Content {
    std::optional<std::string> title;
    std::optional<Color> titleColor;
    std::shared_ptr<const Image> image;
    std::shared_ptr<const Image> background;
};

struct Button::Geometry {
    ipr::Rect title;
    ipr::Rect image;
    ipr::Rect subtitle;
};

struct Button::Storage {
    ButtonType type;
    std::map<uint64_t, Content> contents;
    ButtonInsets contentInsets;
    ButtonInsets titleInsets;
    ButtonInsets imageInsets;
    ButtonHorizontalAlignment horizontal = ButtonHorizontalAlignment::Center;
    ButtonVerticalAlignment vertical = ButtonVerticalAlignment::Center;
    bool toggles = false;
    bool automaticallyUpdates = true;
    bool needsConfigurationUpdate = false;
    bool updatingConfiguration = false;
    bool dirtyText = true;
    bool touchHasHighlighted = false;
    bool animateConfiguration = false;
    bool hasDisplayedContent = false;
    double feedbackAlpha = 1;
    double feedbackFrom = 1;
    double feedbackTarget = 1;
    bool feedbackAnimating = false;
    std::optional<double> feedbackStart;
    bool configurationAnimating = false;
    std::optional<double> configurationStart;
    detail::button::ContentTransition titleTransition;
    detail::button::ContentTransition subtitleTransition;
    detail::button::ContentTransition imageTransition;
    double imageAlphaFrom = 1;
    double imageAlphaTarget = 1;
    ipr::Color backgroundFrom;
    ipr::Color backgroundTarget;

    bool needsLegacyContentUpdate = false;
    ButtonInsets internalTitleInsets;
    double fontSize;
    FontWeight fontWeight = FontWeight::Regular;
    std::optional<ButtonConfiguration> configuration;
    ConfigurationUpdateHandler updateHandler;
    PointerStyleProvider pointerStyleProvider;
    std::shared_ptr<View> background;
    std::shared_ptr<ImageView> backgroundImage;
    std::shared_ptr<ImageView> image;
    std::shared_ptr<Label> title;
    std::shared_ptr<Label> subtitle;
    ipr::Size titleRasterSize;
    ipr::Size subtitleRasterSize;
    std::shared_ptr<const Image> templateImage;
    ipr::Color templateColor;
    std::shared_ptr<const Image> tintedTemplateImage;

    // Template images draw in the foreground color; the tinted copy is kept until the image or
    // color changes.
    std::shared_ptr<const Image> tinted(const std::shared_ptr<const Image> &image, ipr::Color color) {
        if (!image || !image->rendersAsTemplate()) {
            return image;
        }
        if (templateImage != image || templateColor != color || !tintedTemplateImage) {
            templateImage = image;
            templateColor = color;
            tintedTemplateImage = image->withTintColor(Color(color));
        }
        return tintedTemplateImage;
    }

    Content &contentForSetting(ControlState state) {
        const auto found = contents.find(contentKey(state));
        if (found != contents.end()) {
            return found->second;
        }
        return contents[static_cast<uint64_t>(state)];
    }

    void removeEmptyContent(ControlState state) {
        const auto found = contents.find(contentKey(state));
        if (found != contents.end()) {
            const auto &content = found->second;
            if (!content.title && !content.titleColor && !content.image && !content.background) {
                contents.erase(static_cast<uint64_t>(state));
            }
        }
    }

    template <typename T> T resolve(T Content::*field, ControlState state) const {
        const auto found = contents.find(contentKey(state));
        if (found != contents.end() && found->second.*field) {
            return found->second.*field;
        }
        const auto normal = contents.find(0);
        return normal != contents.end() ? normal->second.*field : T{};
    }
};

Button::Button(ButtonType type) : storage_(std::make_unique<Storage>()) {
    storage_->type = type;
    storage_->fontSize = type == ButtonType::Custom ? 18 : 15;
    // The close type (7) enables the pointer interaction.
    if (type == ButtonType::Close) {
        enablePointerInteractionWhenCreated();
    }
}

Button::~Button() = default;

ButtonType Button::buttonType() const {
    return storage_->type;
}

void Button::invalidateContent() {
    storage_->dirtyText = true;
    if (!storage_->updatingConfiguration) {
        storage_->needsConfigurationUpdate = true;
    }
    setNeedsLayout();
}

void Button::setTitle(std::optional<std::string> title, ControlState state) {
    storage_->contentForSetting(state).title = std::move(title);
    storage_->removeEmptyContent(state);
    updatePressFeedback();
    storage_->needsLegacyContentUpdate = true;
    invalidateContent();
}

std::optional<std::string> Button::titleForState(ControlState state) const {
    return storage_->resolve(&Content::title, state);
}

std::optional<std::string> Button::currentTitle() const {
    return titleForState(state());
}

std::optional<std::string> Button::displayedTitle() const {
    if (storage_->configuration && storage_->configuration->title) {
        return storage_->configuration->title;
    }
    return titleForState(state());
}

void Button::setTitleColor(std::optional<Color> color, ControlState state) {
    storage_->contentForSetting(state).titleColor = std::move(color);
    storage_->removeEmptyContent(state);
    invalidateContent();
}

std::optional<Color> Button::titleColorForState(ControlState state) const {
    if (auto color = storage_->resolve(&Content::titleColor, state)) {
        return color;
    }
    if (buttonType() == ButtonType::Custom) {
        return Color::white();
    }
    return (static_cast<uint64_t>(state) & 2) == 0 ? tintColor() : systemDisabledColor();
}

ipr::Color Button::displayedTitleColor() const {
    const auto &traits = traitCollection();
    if (const auto &config = storage_->configuration) {
        auto color = config->foregroundColor.value_or(styleForegroundColor(config->style, tintColor()))
                         .components(traits);
        if (!storage_->automaticallyUpdates) {
            return color;
        }
        if (!isEnabled()) {
            if (!config->foregroundColor) {
                return Color::tertiaryLabel().components(traits);
            }
            color.alpha *= .3f;
        } else if (isHighlighted()) {
            // In light appearance fade the foreground; in dark appearance lighten tinted foregrounds
            // while leaving Gray labels unchanged.
            if (!isDark(traits) || config->style == ButtonConfiguration::Style::Filled) {
                color.alpha *= .75f;
            } else if (config->style == ButtonConfiguration::Style::Plain) {
                color = overlayingWhite(color, .2f);
            } else if (config->style == ButtonConfiguration::Style::Tinted) {
                color = overlayingWhite(color, .1f);
            }
        }
        return color;
    }
    return currentTitleColor().components(traits);
}

Color Button::currentTitleColor() const {
    return *titleColorForState(state());
}

void Button::setImage(std::shared_ptr<const Image> image, ControlState state) {
    storage_->contentForSetting(state).image = std::move(image);
    storage_->removeEmptyContent(state);
    updatePressFeedback();
    storage_->needsLegacyContentUpdate = true;
    invalidateContent();
}

std::shared_ptr<const Image> Button::imageForState(ControlState state) const {
    return storage_->resolve(&Content::image, state);
}

std::shared_ptr<const Image> Button::currentImage() const {
    return imageForState(state());
}

std::shared_ptr<const Image> Button::displayedImage() const {
    if (storage_->configuration && storage_->configuration->image) {
        return storage_->configuration->image;
    }
    return imageForState(state());
}

void Button::setBackgroundImage(std::shared_ptr<const Image> image, ControlState state) {
    storage_->contentForSetting(state).background = std::move(image);
    storage_->removeEmptyContent(state);
    invalidateContent();
}

std::shared_ptr<const Image> Button::backgroundImageForState(ControlState state) const {
    return storage_->resolve(&Content::background, state);
}

std::shared_ptr<const Image> Button::currentBackgroundImage() const {
    return backgroundImageForState(state());
}

void Button::setTitleFontSize(double size) {
    if (!std::isfinite(size) || size <= 0) {
        throw std::invalid_argument("Button font size must be positive and finite");
    }
    storage_->fontSize = size;
    invalidateContent();
}

void Button::setConfiguration(std::optional<ButtonConfiguration> configuration) {
    if (configuration) {
        validate(configuration->contentInsets);
        for (double value : {configuration->fontSize, configuration->subtitleFontSize}) {
            if (!std::isfinite(value) || value <= 0) {
                throw std::invalid_argument("Button configuration font size must be positive and finite");
            }
        }
        for (double value :
             {configuration->imagePadding, configuration->titlePadding, configuration->cornerRadius}) {
            if (!std::isfinite(value) || value < 0) {
                throw std::invalid_argument("Button configuration spacing must be nonnegative and finite");
            }
        }
    }
    const bool changesProvider = storage_->configuration.has_value() != configuration.has_value();
    storage_->configuration = std::move(configuration);
    if (changesProvider) {
        storage_->animateConfiguration = false;
        storage_->configurationAnimating = false;
        storage_->titleTransition.clear();
        storage_->subtitleTransition.clear();
        storage_->imageTransition.clear();
        updatePressFeedback();
    }
    storage_->needsLegacyContentUpdate = false;
    invalidateContent();
}

std::optional<ButtonConfiguration> Button::configuration() const {
    return storage_->configuration;
}

void Button::setConfigurationUpdateHandler(ConfigurationUpdateHandler handler) {
    storage_->updateHandler = std::move(handler);
    setNeedsUpdateConfiguration();
}

void Button::setNeedsUpdateConfiguration() {
    storage_->needsConfigurationUpdate = true;
    setNeedsLayout();
}

void Button::updateConfiguration() {
    if (const auto handler = storage_->updateHandler) {
        handler(std::static_pointer_cast<Button>(shared_from_this()));
    }
}

void Button::ensureSubviews() {
    if (storage_->background) {
        return;
    }
    storage_->background = std::make_shared<View>();
    storage_->background->setUserInteractionEnabled(false);
    storage_->background->setClipsToBounds(true);
    storage_->backgroundImage = std::make_shared<ImageView>();
    storage_->image = std::make_shared<ImageView>();
    storage_->title = makeTextLabel();
    storage_->subtitle = makeTextLabel();
    addSubview(storage_->background);
    addSubview(storage_->backgroundImage);
    addSubview(storage_->image);
    addSubview(storage_->title);
    addSubview(storage_->subtitle);
}

std::shared_ptr<ImageView> Button::imageView() {
    ensureSubviews();
    return storage_->image;
}

std::shared_ptr<Label> Button::titleLabel() {
    ensureSubviews();
    return storage_->title;
}

std::shared_ptr<Label> Button::subtitleLabel() {
    ensureSubviews();
    return storage_->subtitle;
}

ipr::Rect Button::backgroundRectForBounds(ipr::Rect rect) const {
    return rect;
}

ipr::Rect Button::contentRectForBounds(ipr::Rect rect) const {
    if (storage_->configuration) {
        auto insets = storage_->configuration->contentInsets;
        if (layoutsRightToLeft()) {
            std::swap(insets.left, insets.right);
        }
        return inset(rect, insets);
    }
    auto insets = storage_->contentInsets;
    insets.top += storage_->internalTitleInsets.top;
    insets.bottom += storage_->internalTitleInsets.bottom;
    return inset(rect, insets);
}

Button::Geometry Button::contentGeometry(ipr::Rect content) const {
    Geometry result;
    const auto &config = storage_->configuration;
    const auto title = titleSize();
    const auto subtitle = config ? textSize(
                                       config->subtitle,
                                       config->subtitleFontSize,
                                       FontWeight::Regular,
                                       traitCollection().displayScale
                                   )
                                 : ipr::Size{};
    const auto image = displayedImage();
    auto imageSize = image ? image->size() : ipr::Size{};
    auto horizontal = storage_->horizontal;
    if (horizontal == ButtonHorizontalAlignment::Leading) {
        horizontal =
            layoutsRightToLeft() ? ButtonHorizontalAlignment::Right : ButtonHorizontalAlignment::Left;
    } else if (horizontal == ButtonHorizontalAlignment::Trailing) {
        horizontal =
            layoutsRightToLeft() ? ButtonHorizontalAlignment::Left : ButtonHorizontalAlignment::Right;
    }
    if (config) {
        const double titleGap = title.height > 0 && subtitle.height > 0 ? config->titlePadding : 0;
        const ipr::Size text{
            std::max(title.width, subtitle.width), title.height + subtitle.height + titleGap
        };
        const double imageGap = image && text.height > 0 ? config->imagePadding : 0;
        const bool stacked = config->imagePlacement == ButtonImagePlacement::Top ||
                             config->imagePlacement == ButtonImagePlacement::Bottom;
        ipr::Size group{
            stacked ? std::max(imageSize.width, text.width) : imageSize.width + text.width + imageGap,
            stacked ? imageSize.height + text.height + imageGap : std::max(imageSize.height, text.height)
        };
        double x = content.origin.x + (content.size.width - group.width) / 2;
        double y = content.origin.y + (content.size.height - group.height) / 2;
        if (horizontal == ButtonHorizontalAlignment::Left) {
            x = content.origin.x;
        } else if (horizontal == ButtonHorizontalAlignment::Right) {
            x = content.origin.x + content.size.width - group.width;
        }
        if (storage_->vertical == ButtonVerticalAlignment::Top) {
            y = content.origin.y;
        } else if (storage_->vertical == ButtonVerticalAlignment::Bottom) {
            y = content.origin.y + content.size.height - group.height;
        }
        double textX = x;
        double textY = y;
        result.image = {x, y, imageSize.width, imageSize.height};
        if (stacked) {
            result.image.origin.x += (group.width - imageSize.width) / 2;
            textX += (group.width - text.width) / 2;
            if (config->imagePlacement == ButtonImagePlacement::Top) {
                textY += imageSize.height + imageGap;
            } else {
                result.image.origin.y += text.height + imageGap;
            }
        } else {
            const double scale = traitCollection().displayScale;
            if (scale > 0 && storage_->vertical == ButtonVerticalAlignment::Center) {
                // Align the group to a display pixel, then center the shorter item within it.
                const double origin = floorToViewScale(y, scale);
                const double difference = std::round((text.height - imageSize.height) * scale / 2) / scale;
                result.image.origin.y = origin + std::max(0.0, difference);
                textY = origin - std::min(0.0, difference);
            } else {
                result.image.origin.y += (group.height - imageSize.height) / 2;
                textY += (group.height - text.height) / 2;
            }
            const bool imageFirst =
                (config->imagePlacement == ButtonImagePlacement::Leading) != layoutsRightToLeft();
            if (imageFirst) {
                textX += imageSize.width + imageGap;
            } else {
                result.image.origin.x += text.width + imageGap;
            }
        }
        double titleOffset = 0;
        double subtitleOffset = 0;
        if (title.height > 0 && subtitle.height > 0) {
            const auto alignment = resolvedTitleAlignment(*config, true, true, image != nullptr);
            double offset = 0;
            if (alignment == ButtonTitleAlignment::Center) {
                offset = std::abs(title.width - subtitle.width) * 0.5;
            } else if (layoutsRightToLeft() != (alignment == ButtonTitleAlignment::Trailing)) {
                offset = std::abs(title.width - subtitle.width);
            }
            offset = floorToViewScale(offset, traitCollection().displayScale);
            if (title.width >= subtitle.width) {
                subtitleOffset = offset;
            } else {
                titleOffset = offset;
            }
        }
        result.title = {textX + titleOffset, textY, title.width, title.height};
        result.subtitle = {
            textX + subtitleOffset, textY + title.height + titleGap, subtitle.width, subtitle.height
        };
        return result;
    }
    const auto imageArea = inset(content, storage_->imageInsets);
    const auto titleArea = inset(content, storage_->titleInsets);
    imageSize.width = std::min(imageSize.width, imageArea.size.width);
    imageSize.height = std::min(imageSize.height, imageArea.size.height);
    const double titleWidth = std::min(title.width, std::max(0.0, titleArea.size.width - imageSize.width));
    result.image = {imageArea.origin.x, imageArea.origin.y, imageSize.width, imageSize.height};
    result.title = {titleArea.origin.x, titleArea.origin.y, titleWidth, title.height};
    if (horizontal == ButtonHorizontalAlignment::Fill) {
        const double naturalWidth = imageSize.width + titleWidth;
        if (naturalWidth > 0) {
            result.image.size.width *= imageArea.size.width / naturalWidth;
            result.title.size.width *= titleArea.size.width / naturalWidth;
        }
        result.title.origin.x += titleArea.size.width - result.title.size.width;
    } else if (horizontal == ButtonHorizontalAlignment::Left) {
        if (layoutsRightToLeft()) {
            result.image.origin.x += titleWidth;
        } else {
            result.title.origin.x += imageSize.width;
        }
    } else if (horizontal == ButtonHorizontalAlignment::Right) {
        result.image.origin.x +=
            std::max(0.0, imageArea.size.width - imageSize.width - (layoutsRightToLeft() ? 0 : titleWidth));
        result.title.origin.x +=
            titleArea.size.width - titleWidth - (layoutsRightToLeft() ? imageSize.width : 0);
    } else {
        result.image.origin.x += std::max(
            0.0,
            (imageArea.size.width - imageSize.width + (layoutsRightToLeft() ? titleWidth : -titleWidth)) / 2
        );
        result.title.origin.x += (titleArea.size.width - titleWidth +
                                  (layoutsRightToLeft() ? -imageSize.width : imageSize.width)) /
                                 2;
    }
    auto alignVertical = [&](ipr::Rect &rect, ipr::Rect area, bool clamp) {
        if (storage_->vertical == ButtonVerticalAlignment::Fill) {
            rect.size.height = area.size.height;
        } else if (storage_->vertical == ButtonVerticalAlignment::Bottom) {
            rect.origin.y += area.size.height - rect.size.height;
        } else if (storage_->vertical == ButtonVerticalAlignment::Center) {
            const auto offset = (area.size.height - rect.size.height) / 2;
            rect.origin.y += clamp ? std::max(0.0, offset) : offset;
        }
    };
    alignVertical(result.image, imageArea, true);
    alignVertical(result.title, titleArea, false);
    return result;
}

ipr::Rect Button::titleRectForContentRect(ipr::Rect content) const {
    return contentGeometry(content).title;
}

ipr::Rect Button::imageRectForContentRect(ipr::Rect content) const {
    return contentGeometry(content).image;
}

ipr::Size Button::sizeThatFits(ipr::Size) const {
    storage_->internalTitleInsets = {};
    const auto &config = storage_->configuration;
    const auto title = titleSize();
    const auto image = displayedImage();
    const auto imageSize = image ? image->size() : ipr::Size{};
    ipr::Size result;
    ButtonInsets insets = config ? config->contentInsets : storage_->contentInsets;
    if (config) {
        const auto subtitle = textSize(
            config->subtitle, config->subtitleFontSize, FontWeight::Regular, traitCollection().displayScale
        );
        const ipr::Size text{
            std::max(title.width, subtitle.width),
            title.height + subtitle.height +
                (title.height > 0 && subtitle.height > 0 ? config->titlePadding : 0)
        };
        const double gap = image && text.height > 0 ? config->imagePadding : 0;
        const bool stacked = config->imagePlacement == ButtonImagePlacement::Top ||
                             config->imagePlacement == ButtonImagePlacement::Bottom;
        result = {
            stacked ? std::max(text.width, imageSize.width) : text.width + imageSize.width + gap,
            stacked ? text.height + imageSize.height + gap : std::max(text.height, imageSize.height)
        };
    } else {
        result = {title.width + imageSize.width, std::max(title.height, imageSize.height)};
        if (!image && !currentBackgroundImage() && title.height > 0 && insets == ButtonInsets{}) {
            result.width = std::max(30.0, result.width);
            result.height += 12;
            storage_->internalTitleInsets = {6, 0, 6, 0};
        }
    }
    result.width = std::max(0.0, result.width + insets.left + insets.right);
    result.height = std::max(0.0, result.height + insets.top + insets.bottom);
    if (!config) {
        if (const auto background = currentBackgroundImage()) {
            result.width = std::max(result.width, background->size().width);
            result.height = std::max(result.height, background->size().height);
        }
    }
    return result;
}

void Button::layoutSubviews() {
    const auto lifetime = shared_from_this();
    if (storage_->configuration && storage_->needsLegacyContentUpdate) {
        storage_->needsLegacyContentUpdate = false;
        if (const auto title = currentTitle()) {
            storage_->configuration->title = title;
        }
        if (const auto image = currentImage()) {
            storage_->configuration->image = image;
        }
    }
    if (storage_->needsConfigurationUpdate && storage_->configuration && !storage_->updatingConfiguration) {
        storage_->needsConfigurationUpdate = false;
        storage_->updatingConfiguration = true;
        try {
            updateConfiguration();
        } catch (...) {
            storage_->updatingConfiguration = false;
            storage_->needsConfigurationUpdate = true;
            throw;
        }
        storage_->updatingConfiguration = false;
    }
    ensureSubviews();
    const auto config = storage_->configuration;
    const auto content = contentRectForBounds(bounds());
    const auto geometry = contentGeometry(content);
    const auto titleRect = titleRectForContentRect(content);
    const auto imageRect = imageRectForContentRect(content);
    storage_->background->setFrame(backgroundRectForBounds(bounds()));
    storage_->backgroundImage->setFrame(backgroundRectForBounds(bounds()));
    storage_->backgroundImage->setImage(config ? nullptr : currentBackgroundImage());
    storage_->image->setFrame(imageRect);
    const auto previousTitle = labelContentImage(*storage_->title);
    const auto previousSubtitle = labelContentImage(*storage_->subtitle);
    const auto previousImage = storage_->image->image();
    const double previousImageAlpha = storage_->image->alpha();
    const auto &traits = traitCollection();
    const auto previousBackground = storage_->background->backgroundColor().components(traits);
    const bool updatesContent = storage_->dirtyText || storage_->titleRasterSize != titleRect.size ||
                                storage_->subtitleRasterSize != geometry.subtitle.size;
    if (updatesContent) {
        // Highlight dims the image view separately, so only the disabled state affects the tint.
        auto imageColor = tintColor().components(traits);
        if (config) {
            imageColor = config->foregroundColor.value_or(styleForegroundColor(config->style, tintColor()))
                             .components(traits);
            if (!isEnabled() && storage_->automaticallyUpdates) {
                if (config->foregroundColor) {
                    imageColor.alpha *= .3f;
                } else {
                    imageColor = Color::tertiaryLabel().components(traits);
                }
            }
        } else if (!isEnabled()) {
            imageColor = systemDisabledColor().components(traits);
        }
        // An image view rendering with a monochromatic treatment draws the template itself, in its content
        // effect's tint.
        storage_->image->setImage(
            storage_->image->shouldRenderWithMonochromatic() ? displayedImage()
                                                             : storage_->tinted(displayedImage(), imageColor)
        );
    }
    storage_->title->setFrame(titleRect);
    storage_->subtitle->setFrame(geometry.subtitle);
    const auto title = displayedTitle();
    const auto color = displayedTitleColor();
    if (storage_->dirtyText || storage_->titleRasterSize != titleRect.size) {
        updateTextLabel(
            *storage_->title,
            title,
            config && config->titleFont ? *config->titleFont
                                        : Font::systemFont(
                                              config ? config->fontSize : storage_->fontSize,
                                              config ? FontWeight::Regular : storage_->fontWeight
                                          ),
            color
        );
        storage_->titleRasterSize = titleRect.size;
    }
    if (storage_->dirtyText || storage_->subtitleRasterSize != geometry.subtitle.size) {
        updateTextLabel(
            *storage_->subtitle,
            config ? config->subtitle : std::nullopt,
            Font::systemFont(config ? config->subtitleFontSize : storage_->fontSize),
            color
        );
        storage_->subtitleRasterSize = geometry.subtitle.size;
    }
    storage_->dirtyText = false;
    updatePressFeedback();
    applyFeedbackAlpha();
    ipr::Color background{0, 0, 0, 0};
    if (config) {
        switch (config->style) {
            case ButtonConfiguration::Style::Plain:
                break;
            case ButtonConfiguration::Style::Gray:
                background = Color::secondarySystemFill().components(traits);
                break;
            case ButtonConfiguration::Style::Tinted:
                background = tintColor().components(traits);
                background.alpha *= isDark(traits) ? .25f : .18f;
                break;
            case ButtonConfiguration::Style::Filled:
                background = tintColor().components(traits);
                break;
        }
        if (config->backgroundColor) {
            background = config->backgroundColor->components(traits);
        }
        if (storage_->automaticallyUpdates) {
            const bool styled = config->style != ButtonConfiguration::Style::Plain;
            if (!isEnabled()) {
                if (styled && !config->backgroundColor) {
                    background = Color::secondarySystemFill().components(traits);
                    background.alpha *= .75f;
                } else {
                    background.alpha *= .3f;
                }
            } else if (isHighlighted()) {
                // Adjust highlight background opacity or lighten tinted surfaces by appearance style.
                if (!isDark(traits)) {
                    background.alpha *= config->style == ButtonConfiguration::Style::Tinted ? .65f : .75f;
                } else if (config->style == ButtonConfiguration::Style::Tinted) {
                    background.alpha *= .7f;
                } else if (styled) {
                    background = overlayingWhite(
                        background, config->style == ButtonConfiguration::Style::Gray ? .05f : .2f
                    );
                }
            }
        }
    }
    const double imageAlpha =
        config && storage_->automaticallyUpdates && isHighlighted() && isEnabled() ? .75 : 1;
    if (config && updatesContent && storage_->hasDisplayedContent && storage_->animateConfiguration) {
        storage_->titleTransition.begin(previousTitle, labelContentImage(*storage_->title));
        storage_->subtitleTransition.begin(previousSubtitle, labelContentImage(*storage_->subtitle));
        storage_->imageTransition.begin(previousImage, storage_->image->image());
        storage_->imageAlphaFrom = previousImageAlpha;
        storage_->imageAlphaTarget = imageAlpha;
        storage_->image->setAlpha(previousImageAlpha);
        storage_->backgroundFrom = previousBackground;
        storage_->backgroundTarget = background;
        storage_->configurationStart.reset();
        storage_->configurationAnimating = true;
        setLabelContentImage(*storage_->title, storage_->titleTransition.image(0));
        setLabelContentImage(*storage_->subtitle, storage_->subtitleTransition.image(0));
        storage_->image->setImage(storage_->imageTransition.image(0));
        setNeedsAnimationUpdate();
    } else if (updatesContent || !storage_->configurationAnimating) {
        storage_->configurationAnimating = false;
        storage_->titleTransition.clear();
        storage_->subtitleTransition.clear();
        storage_->imageTransition.clear();
        storage_->background->setBackgroundColor(Color(background));
        if (config) {
            storage_->image->setAlpha(imageAlpha);
        }
    }
    storage_->hasDisplayedContent = true;
    storage_->background->layer()->setCornerRadius(config ? config->cornerRadius : 0);
}

void Button::traitCollectionDidChange(const TraitCollection &previous) {
    Control::traitCollectionDidChange(previous);
    if (previous.hasDifferentColorAppearance(traitCollection())) {
        // Colors follow the new appearance at once, as UIKit's trait updates do.
        storage_->animateConfiguration = false;
        storage_->configurationAnimating = false;
        invalidateContent();
    } else if (
        previous.layoutDirection != traitCollection().layoutDirection ||
        previous.displayScale != traitCollection().displayScale
    ) {
        // Title sizes are rounded to the display's pixels.
        invalidateContent();
    }
}

void Button::stateDidChange() {
    Control::stateDidChange();
    updatePressFeedback();
    storage_->needsLegacyContentUpdate = true;
    invalidateContent();
    storage_->needsConfigurationUpdate = true;
}

void Button::touchesBegan(const Touches &touches, const Event &event) {
    if (!isTracking()) {
        storage_->touchHasHighlighted = false;
    }
    Control::touchesBegan(touches, event);
}

// Another view's single-finger single tap never begins over the button; every other recognizer, pans and
// navigation swipes included, may.
bool Button::gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) {
    if (gestureRecognizer.view().get() == this || !gestureRecognizer.isGestureType(GestureType::Tap)) {
        return true;
    }
    const auto *tap = dynamic_cast<const TapGestureRecognizer *>(&gestureRecognizer);
    return !tap || tap->numberOfTouchesRequired() != 1 || tap->numberOfTapsRequired() != 1;
}

void Button::applyFeedbackAlpha() {
    if (!storage_->title) {
        return;
    }
    storage_->title->setAlpha(storage_->feedbackAlpha);
    storage_->subtitle->setAlpha(storage_->feedbackAlpha);
    if (!storage_->configuration) {
        storage_->image->setAlpha(storage_->feedbackAlpha);
    }
}

void Button::updatePressFeedback() {
    auto &s = *storage_;
    if (s.configuration || s.type != ButtonType::System) {
        s.feedbackAlpha = 1;
        s.feedbackTarget = 1;
        s.feedbackAnimating = false;
        s.feedbackStart.reset();
        applyFeedbackAlpha();
        return;
    }
    // UIKit excludes the selected+highlighted title/image from pressedness updates.
    if (isSelected() && isHighlighted()) {
        s.touchHasHighlighted = true;
        return;
    }
    // The highlighted alpha is 0.2 of the base in the light appearance and 0.4 in the dark one.
    const bool dark = traitCollection().userInterfaceStyle == UserInterfaceStyle::Dark;
    const double target = isHighlighted() ? (dark ? .4 : .2) : 1;
    if (target == s.feedbackTarget) {
        return;
    }
    s.feedbackFrom = s.feedbackAlpha;
    s.feedbackTarget = target;
    s.feedbackStart.reset();
    if (isHighlighted() && !s.touchHasHighlighted) {
        s.feedbackAlpha = target;
        s.feedbackAnimating = false;
    } else {
        s.feedbackAnimating = s.feedbackFrom != target;
        if (s.feedbackAnimating) {
            setNeedsAnimationUpdate();
        }
    }
    s.touchHasHighlighted |= isHighlighted();
    applyFeedbackAlpha();
}

bool Button::advanceAnimations(double timestamp) {
    auto &s = *storage_;
    if (!std::isfinite(timestamp)) {
        return s.feedbackAnimating || s.configurationAnimating;
    }
    if (s.feedbackAnimating) {
        if (!s.feedbackStart) {
            s.feedbackStart = timestamp;
        }
        const double fraction = std::clamp((timestamp - *s.feedbackStart) / .47, 0.0, 1.0);
        s.feedbackAlpha =
            std::lerp(s.feedbackFrom, s.feedbackTarget, detail::button::feedbackProgress(fraction));
        s.feedbackAnimating = fraction < 1;
        applyFeedbackAlpha();
    }
    if (s.configurationAnimating) {
        if (!s.configurationStart) {
            s.configurationStart = timestamp;
        }
        const double fraction = std::clamp((timestamp - *s.configurationStart) / .25, 0.0, 1.0);
        const double progress = ViewAnimation::progress(AnimationCurve::EaseInOut, fraction);
        setLabelContentImage(*s.title, s.titleTransition.image(progress));
        setLabelContentImage(*s.subtitle, s.subtitleTransition.image(progress));
        s.image->setImage(s.imageTransition.image(progress));
        s.image->setAlpha(std::lerp(s.imageAlphaFrom, s.imageAlphaTarget, progress));
        const auto from = s.backgroundFrom;
        const auto to = s.backgroundTarget;
        s.background->setBackgroundColor(
            {static_cast<float>(std::lerp(from.red, to.red, progress)),
             static_cast<float>(std::lerp(from.green, to.green, progress)),
             static_cast<float>(std::lerp(from.blue, to.blue, progress)),
             static_cast<float>(std::lerp(from.alpha, to.alpha, progress))}
        );
        s.configurationAnimating = fraction < 1;
        if (!s.configurationAnimating) {
            s.titleTransition.clear();
            s.subtitleTransition.clear();
            s.imageTransition.clear();
        }
    }
    return s.feedbackAnimating || s.configurationAnimating;
}

bool Button::pointMostlyInside(ipr::Point point, const Event *event) const {
    const auto touch = event ? event->firstTouchForView(*this) : nullptr;
    if (touch && touch->type() == PointerKind::Mouse && BehaviorSettings::isDesktopInteractionEnabled()) {
        return pointInside(point);
    }
    return Control::pointMostlyInside(point, event);
}

void Button::sendActionsForEvents(ControlEvent events, const Event *event) {
    const auto lifetime = shared_from_this();
    if (storage_->toggles && includes(controlEventsForActionTriggered(), events)) {
        setSelected(!isSelected());
    }
    storage_->animateConfiguration =
        includes(events, ControlEvent::TouchDragInside) || includes(events, ControlEvent::TouchDragOutside) ||
        includes(events, ControlEvent::TouchDragEnter) || includes(events, ControlEvent::TouchDragExit) ||
        includes(events, ControlEvent::TouchUpInside) || includes(events, ControlEvent::TouchCancel) ||
        includes(events, ControlEvent::PrimaryActionTriggered);
    Control::sendActionsForEvents(events, event);
}

void Button::setContentEdgeInsets(ButtonInsets value) {
    validate(value);
    storage_->contentInsets = value;
    invalidateContent();
}

ButtonInsets Button::contentEdgeInsets() const {
    return storage_->contentInsets;
}

void Button::setTitleEdgeInsets(ButtonInsets value) {
    validate(value);
    storage_->titleInsets = value;
    invalidateContent();
}

ButtonInsets Button::titleEdgeInsets() const {
    return storage_->titleInsets;
}

void Button::setImageEdgeInsets(ButtonInsets value) {
    validate(value);
    storage_->imageInsets = value;
    invalidateContent();
}

ButtonInsets Button::imageEdgeInsets() const {
    return storage_->imageInsets;
}

void Button::setContentHorizontalAlignment(ButtonHorizontalAlignment value) {
    storage_->horizontal = value;
    invalidateContent();
}

ButtonHorizontalAlignment Button::contentHorizontalAlignment() const {
    return storage_->horizontal;
}

void Button::setContentVerticalAlignment(ButtonVerticalAlignment value) {
    storage_->vertical = value;
    invalidateContent();
}

ButtonVerticalAlignment Button::contentVerticalAlignment() const {
    return storage_->vertical;
}

void Button::setSemanticContentAttribute(SemanticContentAttribute attribute) {
    const auto previous = effectiveUserInterfaceLayoutDirection();
    Control::setSemanticContentAttribute(attribute);
    if (effectiveUserInterfaceLayoutDirection() != previous) {
        invalidateContent();
    }
}

// The content draws in the inherited tint.
void Button::tintColorDidChange() {
    Control::tintColorDidChange();
    invalidateContent();
}

void Button::setChangesSelectionAsPrimaryAction(bool value) {
    storage_->toggles = value;
    invalidateContent();
}

bool Button::changesSelectionAsPrimaryAction() const {
    return storage_->toggles;
}

void Button::setAutomaticallyUpdatesConfiguration(bool value) {
    storage_->automaticallyUpdates = value;
    invalidateContent();
}

bool Button::automaticallyUpdatesConfiguration() const {
    return storage_->automaticallyUpdates;
}

double Button::titleFontSize() const {
    return storage_->fontSize;
}

void Button::setTitleFontWeight(FontWeight weight) {
    storage_->fontWeight = weight;
    invalidateContent();
}

FontWeight Button::titleFontWeight() const {
    return storage_->fontWeight;
}

ipr::Size Button::titleSize() const {
    const auto &config = storage_->configuration;
    return textSize(
        displayedTitle(),
        config ? config->fontSize : storage_->fontSize,
        config ? FontWeight::Regular : storage_->fontWeight,
        traitCollection().displayScale,
        storage_->title ? storage_->title->numberOfLines() : 1,
        config ? config->titleFont : std::nullopt
    );
}

const Button::PointerStyleProvider &Button::pointerStyleProvider() const {
    return storage_->pointerStyleProvider;
}

void Button::setPointerStyleProvider(PointerStyleProvider provider) {
    storage_->pointerStyleProvider = std::move(provider);
    if (storage_->pointerStyleProvider) {
        setPointerInteractionEnabled(true);
    }
    invalidatePointerInteraction();
}

std::shared_ptr<PointerRegion> Button::pointerInteractionRegionForRequest(
    PointerInteraction &interaction,
    const PointerRegionRequest &,
    const std::shared_ptr<PointerRegion> &defaultRegion
) {
    if (&interaction != existingPointerInteraction().get()) {
        return nullptr;
    }
    if (isSelected()) {
        return defaultRegion;
    }
    return PointerRegion::regionWithRect(defaultRegion->rect(), "uiui.button.selectedRegion");
}

std::optional<PointerStyle> Button::pointerInteractionStyleForRegion(
    PointerInteraction &interaction, const std::shared_ptr<PointerRegion> &region
) {
    if (&interaction != existingPointerInteraction().get()) {
        return std::nullopt;
    }
    // UIControl's style comes from the hover style, which UiUi does not build: no proposed effect or shape.
    const auto effect = pointerEffect();
    const auto shape = shapeInContainer(superview());
    if (storage_->pointerStyleProvider) {
        return storage_->pointerStyleProvider(*this, effect, shape);
    }
    return PointerStyle::styleWithEffect(effect, shape);
}

PreviewParameters Button::pointerEffectPreviewParameters() {
    PreviewParameters parameters;
    if (const auto &config = storage_->configuration) {
        if (config->style != ButtonConfiguration::Style::Plain || config->backgroundColor) {
            parameters.shadowPath = ipr::Path::roundedRectangle(bounds(), config->cornerRadius);
        }
        return parameters;
    }
    if (buttonType() == ButtonType::Close) {
        parameters.shadowPath = ipr::Path::ellipse(bounds());
    }
    // A selected button's selection indicator (-_selectedIndicatorBounds) is not built.
    return parameters;
}

std::shared_ptr<PointerEffect> Button::pointerEffectWithPreview(TargetedPreview preview) {
    if (const auto &config = storage_->configuration) {
        if (config->style != ButtonConfiguration::Style::Plain || config->backgroundColor) {
            return PointerLiftEffect::effectWithPreview(std::move(preview));
        }
        return PointerEffect::effectWithPreview(std::move(preview));
    }
    if (buttonType() == ButtonType::Close) {
        return PointerLiftEffect::effectWithPreview(std::move(preview));
    }
    if (buttonType() == ButtonType::Custom && backgroundColor().components(traitCollection()).alpha >= 1) {
        return PointerLiftEffect::effectWithPreview(std::move(preview));
    }
    return PointerEffect::effectWithPreview(std::move(preview));
}

std::shared_ptr<PointerEffect> Button::pointerEffect() {
    const auto self = std::static_pointer_cast<Button>(shared_from_this());
    return pointerEffectWithPreview(TargetedPreview(self, pointerEffectPreviewParameters()));
}

std::optional<PointerShape> Button::shapeInContainer(const std::shared_ptr<View> &container) {
    if (!container) {
        return std::nullopt;
    }
    double radius = -1;
    if (const auto &config = storage_->configuration) {
        if (config->style != ButtonConfiguration::Style::Plain || config->backgroundColor) {
            radius = config->cornerRadius;
        }
    } else if (layer()->cornerRadius() > 0) {
        radius = layer()->cornerRadius();
    }
    const auto rect = bounds();
    const auto origin = convertPointToView(rect.origin, container);
    if (!origin) {
        return std::nullopt;
    }
    const ipr::Rect converted{origin->x, origin->y, rect.size.width, rect.size.height};
    return radius >= 0 ? PointerShape::shapeWithRoundedRect(converted, radius)
                       : PointerShape::shapeWithRoundedRect(converted);
}

} // namespace uiui
