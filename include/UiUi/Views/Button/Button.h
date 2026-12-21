//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include "UiUi/Text/Font/Font.h"
#include "UiUi/Views/Control/Control.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "UiUi/Views/Label/Label.h"
#include <map>

namespace uiui {
// UIButtonType. UiUi builds the custom and system buttons' looks; a close button (UIButtonTypeClose, 7)
// enables its pointer interaction and otherwise draws as a custom button: its xmark look is not built.
enum class ButtonType { Custom, System, Close };
enum class ButtonHorizontalAlignment { Center, Left, Right, Fill, Leading, Trailing };
enum class ButtonVerticalAlignment { Center, Top, Bottom, Fill };
enum class ButtonImagePlacement { Top, Leading, Bottom, Trailing };
// UIButton.Configuration.TitleAlignment: how the title and subtitle align with each other.
enum class ButtonTitleAlignment { Automatic, Leading, Center, Trailing };

struct ButtonInsets {
    double top = 0;
    double left = 0;
    double bottom = 0;
    double right = 0;
    bool operator==(const ButtonInsets &) const = default;
};

// Configuration insets are directional: left/right mean leading/trailing here.
struct ButtonConfiguration {
    enum class Style { Plain, Gray, Tinted, Filled };
    Style style = Style::Plain;
    std::optional<std::string> title;
    std::optional<std::string> subtitle;
    std::shared_ptr<const Image> image;
    ButtonInsets contentInsets{7, 12, 7, 12};
    ButtonImagePlacement imagePlacement = ButtonImagePlacement::Leading;
    double imagePadding = 0;
    double titlePadding = 0;
    ButtonTitleAlignment titleAlignment = ButtonTitleAlignment::Automatic;
    double fontSize = 17;
    double subtitleFontSize = 13;
    double cornerRadius = 6;
    std::optional<Color> foregroundColor;
    std::optional<Color> backgroundColor;
    std::optional<Font> titleFont;
};

// UIKit-style content resolution and explicit view-owned composition.
// Menus, SF Symbol configurations and attributed text require separate facilities.
class Button : public Control {
    public:
    using ConfigurationUpdateHandler = std::function<void(std::shared_ptr<Button>)>;

    // UIButton.PointerStyleProvider: the style for the button from its proposed effect and shape.
    using PointerStyleProvider = std::function<std::optional<PointerStyle>(
        Button &button,
        std::shared_ptr<PointerEffect> proposedEffect,
        std::optional<PointerShape> proposedShape
    )>;

    explicit Button(ButtonType type = ButtonType::Custom);

    ~Button() override;

    ButtonType buttonType() const;

    void setTitle(std::optional<std::string> title, ControlState state = ControlState::Normal);

    std::optional<std::string> titleForState(ControlState state) const;

    std::optional<std::string> currentTitle() const;

    void setTitleColor(std::optional<Color> color, ControlState state = ControlState::Normal);

    std::optional<Color> titleColorForState(ControlState state) const;

    Color currentTitleColor() const;

    void setImage(std::shared_ptr<const Image> image, ControlState state = ControlState::Normal);

    std::shared_ptr<const Image> imageForState(ControlState state) const;

    std::shared_ptr<const Image> currentImage() const;

    void setBackgroundImage(std::shared_ptr<const Image> image, ControlState state = ControlState::Normal);

    std::shared_ptr<const Image> backgroundImageForState(ControlState state) const;

    std::shared_ptr<const Image> currentBackgroundImage() const;

    void setContentEdgeInsets(ButtonInsets insets);

    ButtonInsets contentEdgeInsets() const;

    void setTitleEdgeInsets(ButtonInsets insets);

    ButtonInsets titleEdgeInsets() const;

    void setImageEdgeInsets(ButtonInsets insets);

    ButtonInsets imageEdgeInsets() const;

    void setContentHorizontalAlignment(ButtonHorizontalAlignment alignment);

    ButtonHorizontalAlignment contentHorizontalAlignment() const;

    void setContentVerticalAlignment(ButtonVerticalAlignment alignment);

    ButtonVerticalAlignment contentVerticalAlignment() const;

    // The image and title swap sides.
    void setSemanticContentAttribute(SemanticContentAttribute attribute) override;

    void setTitleFontSize(double size);

    double titleFontSize() const;

    void setTitleFontWeight(FontWeight weight);

    FontWeight titleFontWeight() const;

    void setChangesSelectionAsPrimaryAction(bool enabled);

    bool changesSelectionAsPrimaryAction() const;

    void setConfiguration(std::optional<ButtonConfiguration> configuration);

    std::optional<ButtonConfiguration> configuration() const;

    void setConfigurationUpdateHandler(ConfigurationUpdateHandler handler);

    void setAutomaticallyUpdatesConfiguration(bool enabled);

    bool automaticallyUpdatesConfiguration() const;

    void setNeedsUpdateConfiguration();

    virtual void updateConfiguration();

    std::shared_ptr<ImageView> imageView();

    // The labels showing the title and the configuration's subtitle (titleLabel, subtitleLabel).
    std::shared_ptr<Label> titleLabel();

    std::shared_ptr<Label> subtitleLabel();

    virtual ipr::Rect backgroundRectForBounds(ipr::Rect bounds) const;

    virtual ipr::Rect contentRectForBounds(ipr::Rect bounds) const;

    virtual ipr::Rect titleRectForContentRect(ipr::Rect content) const;

    virtual ipr::Rect imageRectForContentRect(ipr::Rect content) const;

    ipr::Size sizeThatFits(ipr::Size availableSize) const override;

    void touchesBegan(const Touches &touches, const Event &event) override;

    ControlEvent controlEventsForActionTriggered() const override {
        return ControlEvent::TouchUpInside;
    }

    // UIControl's rule, except that a mouse with desktop interaction enabled is inside only over the
    // button (a UiUi desktop rule).
    bool pointMostlyInside(ipr::Point point, const Event *event) const override;

    bool gestureRecognizerShouldBegin(const GestureRecognizer &gestureRecognizer) override;

    const PointerStyleProvider &pointerStyleProvider() const;

    // A provider enables the pointer interaction; any change invalidates it.
    void setPointerStyleProvider(PointerStyleProvider provider);

    // For the button's interaction, the default region while selected, otherwise a region of the default
    // region's rectangle identified "com.apple.UIKit.UIButton.selectedRegion" (UIKit's names are
    // reversed), so a selection change enters a new region.
    std::shared_ptr<PointerRegion> pointerInteractionRegionForRequest(
        PointerInteraction &interaction,
        const PointerRegionRequest &request,
        const std::shared_ptr<PointerRegion> &defaultRegion
    ) override;

    std::optional<PointerStyle> pointerInteractionStyleForRegion(
        PointerInteraction &interaction, const std::shared_ptr<PointerRegion> &region
    ) override;

    bool stopsVisualEffectSubviewTintPropagation() const override {
        return true;
    }

    protected:
    bool advanceAnimations(double timestamp) override;

    void layoutSubviews() override;

    void stateDidChange() override;

    void traitCollectionDidChange(const TraitCollection &previous) override;

    void tintColorDidChange() override;

    // A toggle button changes its selection when the events include one of
    // controlEventsForActionTriggered, the content learns the control events (the visual provider's
    // setControlEvent:), then UIControl sends them.
    void sendActionsForEvents(ControlEvent events, const Event *event) override;

    // Lays out and draws the title and image again at the next layout.
    void invalidateContent();

    // The visual provider's effect. With a configuration a lift effect when the configuration's background
    // obscures the content (a gray, tinted or filled style), else the automatic effect; without one a lift
    // effect for a system-provided or custom button with an opaque background color, else the automatic
    // effect.
    virtual std::shared_ptr<PointerEffect> pointerEffectWithPreview(TargetedPreview preview);

    virtual PreviewParameters pointerEffectPreviewParameters();

    // PointerEffectWithPreview of a preview of the button with pointerEffectPreviewParameters.
    std::shared_ptr<PointerEffect> pointerEffect();

    // The visual provider's pointer shape in `container`'s coordinates: the button's visual bounds as a
    // rounded rectangle with their corner radius, or with the default radius when the radius is negative.
    // UiUi's visual bounds are the button's bounds with the configuration's corner radius (or none).
    std::optional<PointerShape> shapeInContainer(const std::shared_ptr<View> &container);

    private:
    // Whether the content lays out right to left: the effective layout direction.
    bool layoutsRightToLeft() const {
        return effectiveUserInterfaceLayoutDirection() == UserInterfaceLayoutDirection::RightToLeft;
    }

    void ensureSubviews();

    void updatePressFeedback();

    void applyFeedbackAlpha();

    std::optional<std::string> displayedTitle() const;

    std::shared_ptr<const Image> displayedImage() const;

    ipr::Color displayedTitleColor() const;

    struct Content;
    struct Geometry;
    struct Storage;
    Geometry contentGeometry(ipr::Rect content) const;

    ipr::Size titleSize() const;

    std::unique_ptr<Storage> storage_;
};
} // namespace uiui
