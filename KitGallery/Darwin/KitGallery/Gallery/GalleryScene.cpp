//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//
#include "KitGallery/Darwin/KitGallery/Gallery/GalleryScene.h"
#include "KitGallery/Darwin/KitGallery/Components/Alert/AlertDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/Button/ButtonDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/CollectionView/CollectionViewDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/ContextMenu/ContextMenuDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/Foundation/FoundationDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/Interactions/FlexDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/LiquidLens/LiquidLensDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/Navigation/NavigationDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/PickerView/PickerViewDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/Pointer/PointerDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/ScrollView/ScrollViewDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/SegmentedControl/SegmentedControlDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/TabBar/TabBarDemo.h"
#include "KitGallery/Darwin/KitGallery/Components/Text/TextDemo.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Text/GalleryLabel.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Wallpaper/GalleryWallpaper.h"
#include "Source/Application/Internal/GlobalState.h"
#include "UiUi/Views/ActivityIndicatorView/ActivityIndicatorView.h"
#include "UiUi/Views/Button/Button.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "UiUi/Views/PageControl/PageControl.h"
#include "UiUi/Views/ProgressView/ProgressView.h"
#include "UiUi/Views/SegmentedControl/SegmentedControl.h"
#include "UiUi/Views/Slider/Slider.h"
#include "UiUi/Views/Stepper/Stepper.h"
#include "UiUi/Views/Switch/Switch.h"
#include "UiUi/Views/VisualEffectView/VisualEffectView.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

namespace {
const std::array<std::string_view, 22> names = {
    "Tab Bar",
    "Segmented Control",
    "Switch",
    "Liquid Lens",
    "Control & Flex",
    "Image View",
    "View",
    "Button",
    "Text",
    "Scroll View",
    "Navigation",
    "Collection View",
    "Alert",
    "Slider",
    "Visual Effect",
    "Progress View",
    "Activity Indicator",
    "Stepper",
    "Page Control",
    "Pointer",
    "Picker View",
    "Context Menu"
};
const std::array<std::string_view, 22> descriptions = {
    "Tap a tab, or hold and drag the selection lens.",
    "Selection, disabled segments, sizing and momentary interaction.",
    "Tap or drag. Left: enabled off/on. Right: disabled off/on.",
    "Shared liquid material in switches and the tab bar. Hold and drag to lift.",
    "Press and drag to inspect deformation and spring recovery.",
    "iPadOS wallpaper: resize, aspect fit and aspect fill (left to right).",
    "Hierarchy, corner radii and clipping. Left allows its child to overflow.",
    "Stateful titles, configurations, selection toggles and disabled appearance.",
    "Native text layout: multilingual runs, wrapping, truncation and baselines. Resize to reflow.",
    "Drag vertically, or swipe the horizontal pages. Grab a moving scroll to interrupt it.",
    "Push and pop pages. Preview Back lets you inspect progress, finish, or cancel.",
    "Compositional layout: swipe the centered carousel, scroll past the pinned headers, tap to select.",
    "Present alerts with one to three actions, and preferred, destructive and disabled actions.",
    "Drag the glass thumb, inspect Control Center platter blur, tinting and value icons.",
    "All system, light, dark and classic blur materials, vibrancy hierarchy, and liquid glass over live "
    "wallpapers.",
    "Animated determinate progress in default and bar styles with custom track and fill tints.",
    "Indeterminate 8-spoke spinner in medium and large styles with color overrides and playback.",
    "Increment and decrement values with wrapping, autorepeat acceleration and disabled states.",
    "Interactive capsule page dots with prominent platters, tap stepping and continuous scrubbing.",
    "Mouse and trackpad: pointer effects and shapes, regions, bar buttons, wheel scrolling, pinch, secondary "
    "click and pointer lock.",
    "Choose a column count and row style, then spin a wheel or tap a row.",
    "Long-press or right-click targets for rich previews, compact menus, layouts, submenus, deferred loading "
    "and collection items."
};

class GalleryButton : public uiui::Control {
    public:
    // A button whose primary action triggers on TouchUpInside.
    uiui::ControlEvent controlEventsForActionTriggered() const override {
        return uiui::ControlEvent::TouchUpInside;
    }

    protected:
    void stateDidChange() override {
        setBackgroundColor(
            isHighlighted() ? uiui::Color::systemFill()
            : isSelected()  ? uiui::Color::systemBlue().withAlphaComponent(0.18f)
                            : uiui::Color::tertiarySystemFill()
        );
    }
};

std::shared_ptr<uiui::Label>
label(std::string_view text, ipr::Size size, double fontSize, bool emphasized, size_t lines = 1) {
    auto view = makeGalleryLabel(std::string(text), fontSize, emphasized, lines);
    view->setFrame({0, 0, size.width, size.height});
    return view;
}

std::shared_ptr<uiui::Control> button(std::string_view text, double width) {
    auto control = std::make_shared<GalleryButton>();
    control->layer()->setCornerRadius(8);
    control->setBackgroundColor(uiui::Color::tertiarySystemFill());
    auto caption = label(text, {width - 24, 22}, 13, true);
    caption->setFrame({12, 11, width - 24, 22});
    control->addSubview(caption);
    return control;
}

class SliderStandalonePreview final : public uiui::View {
    public:
    static std::shared_ptr<SliderStandalonePreview> create() {
        auto view = std::make_shared<SliderStandalonePreview>();
        view->wallpaper_ = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::Waves);
        view->addSubview(view->wallpaper_);
        view->scrim_ = std::make_shared<uiui::View>();
        view->scrim_->setBackgroundColor(uiui::Color::black().withAlphaComponent(0.13f));
        view->scrim_->setUserInteractionEnabled(false);
        view->addSubview(view->scrim_);

        view->platter_ = std::make_shared<uiui::VisualEffectView>(
            uiui::BlurEffect::effectWithStyle(uiui::BlurEffectStyle::SystemThinMaterial)
        );
        view->platter_->setContinuousCornerRadius(24);
        view->addSubview(view->platter_);

        view->caption_ = makeGalleryLabel("DISPLAY BRIGHTNESS · 72%", 13, true);
        view->platter_->contentView()->addSubview(view->caption_);

        view->brightness_ = std::make_shared<uiui::Slider>();
        view->brightness_->setValue(0.72f);
        view->brightness_->setMinimumValueImage(uiui::Image::systemNamed("sun.min"));
        view->brightness_->setMaximumValueImage(uiui::Image::systemNamed("sun.max.fill"));
        const std::weak_ptr<uiui::Label> weakCaption = view->caption_;
        const std::weak_ptr<uiui::View> weakScrim = view->scrim_;
        const std::weak_ptr<uiui::Slider> weakSlider = view->brightness_;
        view->brightness_->setAction([weakCaption, weakScrim, weakSlider](auto) {
            const auto slider = weakSlider.lock();
            if (!slider) {
                return;
            }
            const float v = slider->value();
            if (const auto caption = weakCaption.lock()) {
                caption->setText(
                    "DISPLAY BRIGHTNESS · " + std::to_string(static_cast<int>(std::round(v * 100.0f))) + "%"
                );
            }
            if (const auto scrim = weakScrim.lock()) {
                scrim->setBackgroundColor(uiui::Color::black().withAlphaComponent(0.45f * (1.0f - v)));
            }
        });
        view->platter_->contentView()->addSubview(view->brightness_);

        view->volume_ = std::make_shared<uiui::Slider>();
        view->volume_->setValue(0.65f);
        view->volume_->setMinimumTrackTintColor(uiui::Color::systemOrange());
        view->volume_->setMinimumValueImage(uiui::Image::systemNamed("speaker.fill"));
        view->volume_->setMaximumValueImage(uiui::Image::systemNamed("speaker.wave.3.fill"));
        view->platter_->contentView()->addSubview(view->volume_);
        return view;
    }

    protected:
    void layoutSubviews() override {
        const auto size = bounds().size;
        wallpaper_->setFrame({0, 0, size.width, size.height});
        scrim_->setFrame({0, 0, size.width, size.height});
        const double cardWidth = std::min(420.0, std::max(160.0, size.width - 48.0));
        constexpr double cardHeight = 152.0;
        platter_->setFrame(
            {std::round((size.width - cardWidth) / 2),
             std::round((size.height - cardHeight) / 2),
             cardWidth,
             cardHeight}
        );
        caption_->setFrame({20, 18, std::max(40.0, cardWidth - 40), 20});
        brightness_->setFrame({20, 50, std::max(60.0, cardWidth - 40), 34});
        volume_->setFrame({20, 98, std::max(60.0, cardWidth - 40), 34});
    }

    private:
    std::shared_ptr<GalleryWallpaperView> wallpaper_;
    std::shared_ptr<uiui::View> scrim_;
    std::shared_ptr<uiui::VisualEffectView> platter_;
    std::shared_ptr<uiui::Label> caption_;
    std::shared_ptr<uiui::Slider> brightness_;
    std::shared_ptr<uiui::Slider> volume_;
};

class ProgressStandalonePreview final : public uiui::View {
    public:
    static std::shared_ptr<ProgressStandalonePreview> create() {
        auto view = std::make_shared<ProgressStandalonePreview>();
        view->wallpaper_ = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::CirclesPink);
        view->addSubview(view->wallpaper_);

        view->platter_ = std::make_shared<uiui::VisualEffectView>(
            uiui::BlurEffect::effectWithStyle(uiui::BlurEffectStyle::SystemThinMaterial)
        );
        view->platter_->setContinuousCornerRadius(22);
        view->addSubview(view->platter_);

        view->caption_ = makeGalleryLabel("Transferring Assets · 65%", 14, true);
        view->platter_->contentView()->addSubview(view->caption_);

        view->primary_ = std::make_shared<uiui::ProgressView>(uiui::ProgressViewStyle::Default);
        view->primary_->setProgress(0.65f);
        view->platter_->contentView()->addSubview(view->primary_);

        view->bar_ = std::make_shared<uiui::ProgressView>(uiui::ProgressViewStyle::Bar);
        view->bar_->setProgress(0.45f);
        view->platter_->contentView()->addSubview(view->bar_);

        view->tinted_ = std::make_shared<uiui::ProgressView>(uiui::ProgressViewStyle::Default);
        view->tinted_->setProgress(0.8f);
        view->tinted_->setProgressTintColor(uiui::Color::systemGreen());
        view->tinted_->setTrackTintColor(uiui::Color::systemGreen().withAlphaComponent(0.2f));
        view->platter_->contentView()->addSubview(view->tinted_);

        view->advance_ = std::make_shared<uiui::Button>(uiui::ButtonType::System);
        uiui::ButtonConfiguration configuration;
        configuration.style = uiui::ButtonConfiguration::Style::Tinted;
        configuration.title = "Advance (+25%)";
        configuration.cornerRadius = 10;
        view->advance_->setConfiguration(configuration);
        auto stepState = std::make_shared<float>(0.65f);
        const std::weak_ptr<uiui::ProgressView> weakProgress = view->primary_;
        const std::weak_ptr<uiui::Label> weakCaption = view->caption_;
        view->advance_->setAction([stepState, weakProgress, weakCaption](auto) {
            *stepState = *stepState >= 1.0f ? 0.25f : std::min(1.0f, *stepState + 0.25f);
            if (const auto progress = weakProgress.lock()) {
                progress->setProgress(*stepState, true);
            }
            if (const auto caption = weakCaption.lock()) {
                caption->setText(
                    "Transferring Assets · " +
                    std::to_string(static_cast<int>(std::round(*stepState * 100.0f))) + "%"
                );
            }
        });
        view->platter_->contentView()->addSubview(view->advance_);
        return view;
    }

    protected:
    void layoutSubviews() override {
        const auto size = bounds().size;
        wallpaper_->setFrame({0, 0, size.width, size.height});
        const double cardWidth = std::min(400.0, std::max(160.0, size.width - 48.0));
        constexpr double cardHeight = 188.0;
        platter_->setFrame(
            {std::round((size.width - cardWidth) / 2),
             std::round((size.height - cardHeight) / 2),
             cardWidth,
             cardHeight}
        );
        const double innerWidth = std::max(40.0, cardWidth - 40.0);
        caption_->setFrame({20, 18, innerWidth, 22});
        primary_->setFrame({20, 54, innerWidth, 4});
        bar_->setFrame({20, 76, innerWidth, 2});
        tinted_->setFrame({20, 98, innerWidth, 4});
        advance_->setFrame({20, 126, innerWidth, 42});
    }

    private:
    std::shared_ptr<GalleryWallpaperView> wallpaper_;
    std::shared_ptr<uiui::VisualEffectView> platter_;
    std::shared_ptr<uiui::Label> caption_;
    std::shared_ptr<uiui::ProgressView> primary_;
    std::shared_ptr<uiui::ProgressView> bar_;
    std::shared_ptr<uiui::ProgressView> tinted_;
    std::shared_ptr<uiui::Button> advance_;
};

class ActivityStandalonePreview final : public uiui::View {
    public:
    static std::shared_ptr<ActivityStandalonePreview> create() {
        auto view = std::make_shared<ActivityStandalonePreview>();
        view->wallpaper_ = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::CirclesBlue);
        view->addSubview(view->wallpaper_);

        view->platter_ = std::make_shared<uiui::VisualEffectView>(
            uiui::BlurEffect::effectWithStyle(uiui::BlurEffectStyle::SystemThinMaterial)
        );
        view->platter_->setContinuousCornerRadius(24);
        view->addSubview(view->platter_);

        view->large_ = std::make_shared<uiui::ActivityIndicatorView>(uiui::ActivityIndicatorViewStyle::Large);
        view->large_->startAnimating();
        view->platter_->contentView()->addSubview(view->large_);

        view->blue_ = std::make_shared<uiui::ActivityIndicatorView>(uiui::ActivityIndicatorViewStyle::Medium);
        view->blue_->setColor(uiui::Color::systemBlue());
        view->blue_->startAnimating();
        view->platter_->contentView()->addSubview(view->blue_);

        view->orange_ =
            std::make_shared<uiui::ActivityIndicatorView>(uiui::ActivityIndicatorViewStyle::Medium);
        view->orange_->setColor(uiui::Color::systemOrange());
        view->orange_->startAnimating();
        view->platter_->contentView()->addSubview(view->orange_);

        view->toggle_ = std::make_shared<uiui::Switch>();
        view->toggle_->setOn(true);
        const std::weak_ptr<uiui::ActivityIndicatorView> weakLarge = view->large_;
        const std::weak_ptr<uiui::ActivityIndicatorView> weakBlue = view->blue_;
        const std::weak_ptr<uiui::ActivityIndicatorView> weakOrange = view->orange_;
        const std::weak_ptr<uiui::Switch> weakToggle = view->toggle_;
        view->toggle_->setAction([weakLarge, weakBlue, weakOrange, weakToggle](auto) {
            const auto toggle = weakToggle.lock();
            if (!toggle) {
                return;
            }
            const bool running = toggle->isOn();
            for (const auto &weak : {weakLarge, weakBlue, weakOrange}) {
                if (const auto indicator = weak.lock()) {
                    if (running) {
                        indicator->startAnimating();
                    } else {
                        indicator->stopAnimating();
                    }
                }
            }
        });
        view->platter_->contentView()->addSubview(view->toggle_);
        return view;
    }

    protected:
    void layoutSubviews() override {
        const auto size = bounds().size;
        wallpaper_->setFrame({0, 0, size.width, size.height});
        constexpr double cardWidth = 240.0;
        constexpr double cardHeight = 168.0;
        platter_->setFrame(
            {std::round((size.width - cardWidth) / 2),
             std::round((size.height - cardHeight) / 2),
             cardWidth,
             cardHeight}
        );
        large_->setFrame({(cardWidth - 37) / 2, 24, 37, 37});
        blue_->setFrame({cardWidth / 2 - 42, 78, 20, 20});
        orange_->setFrame({cardWidth / 2 + 22, 78, 20, 20});
        toggle_->setFrame({(cardWidth - 63) / 2, 118, 63, 28});
    }

    private:
    std::shared_ptr<GalleryWallpaperView> wallpaper_;
    std::shared_ptr<uiui::VisualEffectView> platter_;
    std::shared_ptr<uiui::ActivityIndicatorView> large_;
    std::shared_ptr<uiui::ActivityIndicatorView> blue_;
    std::shared_ptr<uiui::ActivityIndicatorView> orange_;
    std::shared_ptr<uiui::Switch> toggle_;
};

class StepperStandalonePreview final : public uiui::View {
    public:
    static std::shared_ptr<StepperStandalonePreview> create() {
        auto view = std::make_shared<StepperStandalonePreview>();
        view->setBackgroundColor(uiui::Color::systemGroupedBackground());
        view->card_ = std::make_shared<uiui::View>();
        view->card_->setBackgroundColor(uiui::Color::secondarySystemGroupedBackground());
        view->card_->layer()->setCornerRadius(16);
        view->addSubview(view->card_);

        auto standard = std::make_shared<uiui::Stepper>();
        standard->setMinimumValue(0);
        standard->setMaximumValue(10);
        standard->setValue(3);
        auto standardLabel = makeGalleryLabel("Quantity: 3", 15, true);
        const std::weak_ptr<uiui::Label> weakStandardLabel = standardLabel;
        const std::weak_ptr<uiui::Stepper> weakStandard = standard;
        standard->setAction([weakStandardLabel, weakStandard](auto) {
            if (const auto stepper = weakStandard.lock()) {
                if (const auto label = weakStandardLabel.lock()) {
                    label->setText("Quantity: " + std::to_string(static_cast<int>(stepper->value())));
                }
            }
        });

        auto wrapping = std::make_shared<uiui::Stepper>();
        wrapping->setMinimumValue(1);
        wrapping->setMaximumValue(5);
        wrapping->setValue(5);
        wrapping->setWraps(true);
        auto wrappingLabel = makeGalleryLabel("Wraps (1–5): 5", 15, false);
        const std::weak_ptr<uiui::Label> weakWrappingLabel = wrappingLabel;
        const std::weak_ptr<uiui::Stepper> weakWrapping = wrapping;
        wrapping->setAction([weakWrappingLabel, weakWrapping](auto) {
            if (const auto stepper = weakWrapping.lock()) {
                if (const auto label = weakWrappingLabel.lock()) {
                    label->setText("Wraps (1–5): " + std::to_string(static_cast<int>(stepper->value())));
                }
            }
        });

        view->rows_[0] = {standardLabel, standard};
        view->rows_[1] = {wrappingLabel, wrapping};
        for (const auto &[caption, stepper] : view->rows_) {
            view->card_->addSubview(caption);
            view->card_->addSubview(stepper);
        }
        return view;
    }

    protected:
    void layoutSubviews() override {
        const auto size = bounds().size;
        const double cardWidth = std::min(380.0, std::max(180.0, size.width - 48.0));
        constexpr double cardHeight = 124.0;
        card_->setFrame(
            {std::round((size.width - cardWidth) / 2),
             std::round((size.height - cardHeight) / 2),
             cardWidth,
             cardHeight}
        );
        for (size_t i = 0; i < rows_.size(); ++i) {
            const double y = 18.0 + i * 56.0;
            rows_[i].first->setFrame({20, y + 5, std::max(40.0, cardWidth - 140), 22});
            const auto fitting = rows_[i].second->sizeThatFits({94, 32});
            rows_[i].second->setFrame({cardWidth - fitting.width - 20, y, fitting.width, fitting.height});
        }
    }

    private:
    std::shared_ptr<uiui::View> card_;
    std::array<std::pair<std::shared_ptr<uiui::Label>, std::shared_ptr<uiui::Stepper>>, 2> rows_;
};

class PageControlStandalonePreview final : public uiui::View {
    public:
    static std::shared_ptr<PageControlStandalonePreview> create() {
        auto view = std::make_shared<PageControlStandalonePreview>();
        view->wallpaper_ = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::MiniPurple);
        view->addSubview(view->wallpaper_);

        view->prominent_ = std::make_shared<uiui::PageControl>();
        view->prominent_->setNumberOfPages(6);
        view->prominent_->setCurrentPage(2);
        view->prominent_->setBackgroundStyle(uiui::PageControlBackgroundStyle::Prominent);
        view->addSubview(view->prominent_);

        view->windowed_ = std::make_shared<uiui::PageControl>();
        view->windowed_->setNumberOfPages(12);
        view->windowed_->setCurrentPage(5);
        view->windowed_->setBackgroundStyle(uiui::PageControlBackgroundStyle::Prominent);
        view->addSubview(view->windowed_);
        return view;
    }

    protected:
    void layoutSubviews() override {
        const auto size = bounds().size;
        wallpaper_->setFrame({0, 0, size.width, size.height});
        const auto s1 = prominent_->sizeThatFits({size.width, 32});
        prominent_->setFrame(
            {std::round((size.width - s1.width) / 2),
             std::round(size.height / 2 - s1.height - 12),
             s1.width,
             s1.height}
        );
        const auto s2 = windowed_->sizeThatFits({size.width, 32});
        windowed_->setFrame(
            {std::round((size.width - s2.width) / 2), std::round(size.height / 2 + 12), s2.width, s2.height}
        );
    }

    private:
    std::shared_ptr<GalleryWallpaperView> wallpaper_;
    std::shared_ptr<uiui::PageControl> prominent_;
    std::shared_ptr<uiui::PageControl> windowed_;
};
} // namespace

struct VisualEffectShowcaseView::Impl {
    struct SectionBadge {
        std::shared_ptr<uiui::VisualEffectView> platter;
        std::shared_ptr<uiui::VisualEffectView> vibrancy;
        std::shared_ptr<uiui::Label> label;
    };

    struct GlassTile {
        std::shared_ptr<uiui::VisualEffectView> card;
        std::shared_ptr<uiui::ImageView> icon;
        std::shared_ptr<uiui::Label> title;
        std::shared_ptr<uiui::Label> subtitle;
    };

    struct GlassContainerPill {
        std::shared_ptr<uiui::VisualEffectView> pill;
        std::shared_ptr<uiui::Label> label;
    };

    struct SystemMaterialTile {
        std::shared_ptr<uiui::VisualEffectView> card;
        std::shared_ptr<uiui::VisualEffectView> titleVibrancy;
        std::shared_ptr<uiui::Label> title;
        std::shared_ptr<uiui::VisualEffectView> subtitleVibrancy;
        std::shared_ptr<uiui::Label> subtitle;
        std::shared_ptr<uiui::VisualEffectView> fillVibrancy;
        std::shared_ptr<uiui::View> accentBar;
    };

    struct ClassicBlurTile {
        std::shared_ptr<uiui::VisualEffectView> card;
        std::shared_ptr<uiui::Label> title;
        std::shared_ptr<uiui::VisualEffectView> subtitleVibrancy;
        std::shared_ptr<uiui::Label> subtitle;
    };

    struct VibrancyTextRow {
        std::shared_ptr<uiui::VisualEffectView> vibrancy;
        std::shared_ptr<uiui::Label> title;
        std::shared_ptr<uiui::Label> apiName;
    };

    struct VibrancyFillItem {
        std::shared_ptr<uiui::VisualEffectView> fillVibrancy;
        std::shared_ptr<uiui::View> swatch;
        std::shared_ptr<uiui::VisualEffectView> labelVibrancy;
        std::shared_ptr<uiui::Label> caption;
    };

    std::shared_ptr<GalleryWallpaperView> wallpaper;
    std::shared_ptr<uiui::ScrollView> scroll;

    std::shared_ptr<uiui::VisualEffectView> inspectorPlatter;
    std::shared_ptr<uiui::VisualEffectView> inspectorPrimaryVibrancy;
    std::shared_ptr<uiui::VisualEffectView> inspectorSecondaryVibrancy;
    std::shared_ptr<uiui::Label> wallpaperHeading;
    std::shared_ptr<uiui::SegmentedControl> wallpaperPicker;
    std::shared_ptr<uiui::Label> radiusTitle;
    std::shared_ptr<uiui::Label> radiusReadout;
    std::shared_ptr<uiui::Slider> cornerRadiusSlider;
    std::shared_ptr<uiui::Label> spacingTitle;
    std::shared_ptr<uiui::Label> spacingReadout;
    std::shared_ptr<uiui::Slider> spacingSlider;
    std::shared_ptr<uiui::Label> tintAmountTitle;
    std::shared_ptr<uiui::Label> tintAmountReadout;
    std::shared_ptr<uiui::Button> tintAmountResetButton;
    std::shared_ptr<uiui::Slider> tintAmountSlider;

    std::array<SectionBadge, 6> badges;
    std::array<GlassTile, 4> glassTiles;
    std::shared_ptr<uiui::VisualEffectView> glassContainer;
    std::array<GlassContainerPill, 3> containerPills;
    std::array<SystemMaterialTile, 5> adaptiveTiles;
    std::array<SystemMaterialTile, 5> lightTiles;
    std::array<SystemMaterialTile, 5> darkTiles;
    std::array<ClassicBlurTile, 5> classicTiles;

    std::shared_ptr<uiui::VisualEffectView> vibrancyPlatter;
    std::array<VibrancyTextRow, 4> vibrancyTextRows;
    std::shared_ptr<uiui::VisualEffectView> separatorVibrancy;
    std::shared_ptr<uiui::Label> separatorLabel;
    std::shared_ptr<uiui::View> separatorLine;
    std::array<VibrancyFillItem, 3> vibrancyFills;

    double blockCornerRadius = 20.0;
    double glassSpacing = 24.0;
    // The amount previewed in place of the system's.
    std::optional<double> tintAmountOverride;
    uiui::detail::Subscription glassTintSubscription;

    void showTintAmount() {
        const double amount =
            tintAmountOverride.value_or(uiui::detail::GlobalState::shared().glassTintAmount());
        tintAmountSlider->setValue(static_cast<float>(amount));
        tintAmountReadout->setText(std::to_string(static_cast<int>(std::round(amount * 100.0))) + "%");
        tintAmountResetButton->setHidden(!tintAmountOverride);
    }
};

VisualEffectShowcaseView::VisualEffectShowcaseView() : impl_(std::make_unique<Impl>()) {}

VisualEffectShowcaseView::~VisualEffectShowcaseView() = default;

std::shared_ptr<VisualEffectShowcaseView> VisualEffectShowcaseView::create() {
    auto showcase = std::make_shared<VisualEffectShowcaseView>();
    auto &d = *showcase->impl_;

    d.wallpaper = std::make_shared<GalleryWallpaperView>(GalleryWallpaper::CirclesBlue);
    showcase->addSubview(d.wallpaper);

    d.scroll = std::make_shared<uiui::ScrollView>();
    d.scroll->setBackgroundColor(uiui::Color::clear());
    d.scroll->setAlwaysBounceVertical(true);
    d.scroll->setDelaysContentTouches(false);
    showcase->addSubview(d.scroll);

    const std::string wallpaperGroup =
        "VisualEffectShowcase.Wallpaper." + std::to_string(showcase->layer()->renderID());
    // Inspector platter over chrome material.
    auto inspectorBlur = uiui::BlurEffect::effectWithStyle(uiui::BlurEffectStyle::SystemChromeMaterial);
    d.inspectorPlatter = std::make_shared<uiui::VisualEffectView>(inspectorBlur, wallpaperGroup);
    d.inspectorPlatter->setContinuousCornerRadius(22.0);
    d.scroll->addSubview(d.inspectorPlatter);

    d.inspectorPrimaryVibrancy = std::make_shared<uiui::VisualEffectView>(
        uiui::VibrancyEffect::effectForBlurEffect(inspectorBlur, uiui::VibrancyEffectStyle::Label)
    );
    d.inspectorPrimaryVibrancy->setUserInteractionEnabled(false);
    d.inspectorPlatter->contentView()->addSubview(d.inspectorPrimaryVibrancy);

    d.inspectorSecondaryVibrancy = std::make_shared<uiui::VisualEffectView>(
        uiui::VibrancyEffect::effectForBlurEffect(inspectorBlur, uiui::VibrancyEffectStyle::SecondaryLabel)
    );
    d.inspectorSecondaryVibrancy->setUserInteractionEnabled(false);
    d.inspectorPlatter->contentView()->addSubview(d.inspectorSecondaryVibrancy);

    d.wallpaperHeading = std::make_shared<uiui::Label>();
    d.wallpaperHeading->setFont(uiui::Font::systemFont(11, uiui::FontWeight::Semibold));
    d.wallpaperHeading->setText("BACKDROP WALLPAPER");
    d.inspectorSecondaryVibrancy->contentView()->addSubview(d.wallpaperHeading);

    d.wallpaperPicker = std::make_shared<uiui::SegmentedControl>();
    d.wallpaperPicker->setSegments({{"Circles"}, {"Waves"}, {"Pink"}, {"Mini"}});
    d.wallpaperPicker->setSelectedSegmentIndex(0);
    const std::weak_ptr<GalleryWallpaperView> weakWallpaper = d.wallpaper;
    const std::weak_ptr<uiui::SegmentedControl> weakPicker = d.wallpaperPicker;
    d.wallpaperPicker->setAction([weakWallpaper, weakPicker](auto) {
        const auto wallpaper = weakWallpaper.lock();
        const auto picker = weakPicker.lock();
        if (!wallpaper || !picker || !picker->selectedSegmentIndex()) {
            return;
        }
        constexpr std::array<GalleryWallpaper, 4> choices = {
            GalleryWallpaper::CirclesBlue,
            GalleryWallpaper::Waves,
            GalleryWallpaper::CirclesPink,
            GalleryWallpaper::MiniPurple,
        };
        const size_t idx = std::min(*picker->selectedSegmentIndex(), choices.size() - 1);
        wallpaper->setWallpaper(choices[idx]);
    });
    d.inspectorPlatter->contentView()->addSubview(d.wallpaperPicker);

    d.radiusTitle = std::make_shared<uiui::Label>();
    d.radiusTitle->setFont(uiui::Font::systemFont(13, uiui::FontWeight::Semibold));
    d.radiusTitle->setText("Block Corner Radius");
    d.inspectorPrimaryVibrancy->contentView()->addSubview(d.radiusTitle);

    d.radiusReadout = std::make_shared<uiui::Label>();
    d.radiusReadout->setFont(uiui::Font::systemFont(13, uiui::FontWeight::Semibold));
    d.radiusReadout->setTextAlignment(uiui::TextAlignment::Right);
    d.radiusReadout->setText("20 pt");
    d.inspectorSecondaryVibrancy->contentView()->addSubview(d.radiusReadout);

    d.cornerRadiusSlider = std::make_shared<uiui::Slider>();
    d.cornerRadiusSlider->setMinimumValue(0.0f);
    d.cornerRadiusSlider->setMaximumValue(34.0f);
    d.cornerRadiusSlider->setValue(20.0f);
    d.cornerRadiusSlider->setMinimumValueImage(uiui::Image::systemNamed("square.on.square"));
    d.cornerRadiusSlider->setMaximumValueImage(uiui::Image::systemNamed("circlebadge.fill"));
    const std::weak_ptr<VisualEffectShowcaseView> weakShowcase = showcase;
    const std::weak_ptr<uiui::Slider> weakRadiusSlider = d.cornerRadiusSlider;
    d.cornerRadiusSlider->setAction([weakShowcase, weakRadiusSlider](auto) {
        const auto owner = weakShowcase.lock();
        const auto slider = weakRadiusSlider.lock();
        if (owner && slider) {
            owner->applyBlockCornerRadius(slider->value());
        }
    });
    d.inspectorPlatter->contentView()->addSubview(d.cornerRadiusSlider);

    d.spacingTitle = std::make_shared<uiui::Label>();
    d.spacingTitle->setFont(uiui::Font::systemFont(13, uiui::FontWeight::Semibold));
    d.spacingTitle->setText("Glass Merge Spacing");
    d.inspectorPrimaryVibrancy->contentView()->addSubview(d.spacingTitle);

    d.spacingReadout = std::make_shared<uiui::Label>();
    d.spacingReadout->setFont(uiui::Font::systemFont(13, uiui::FontWeight::Semibold));
    d.spacingReadout->setTextAlignment(uiui::TextAlignment::Right);
    d.spacingReadout->setText("24 pt");
    d.inspectorSecondaryVibrancy->contentView()->addSubview(d.spacingReadout);

    d.spacingSlider = std::make_shared<uiui::Slider>();
    d.spacingSlider->setMinimumValue(0.0f);
    d.spacingSlider->setMaximumValue(44.0f);
    d.spacingSlider->setValue(24.0f);
    d.spacingSlider->setMinimumValueImage(uiui::Image::systemNamed("rectangle.split.3x1"));
    d.spacingSlider->setMaximumValueImage(uiui::Image::systemNamed("drop.halffull"));
    const std::weak_ptr<uiui::Slider> weakSpacingSlider = d.spacingSlider;
    d.spacingSlider->setAction([weakShowcase, weakSpacingSlider](auto) {
        const auto owner = weakShowcase.lock();
        const auto slider = weakSpacingSlider.lock();
        if (owner && slider) {
            owner->applyGlassSpacing(slider->value());
        }
    });
    d.inspectorPlatter->contentView()->addSubview(d.spacingSlider);

    d.tintAmountTitle = std::make_shared<uiui::Label>();
    d.tintAmountTitle->setFont(uiui::Font::systemFont(13, uiui::FontWeight::Semibold));
    d.tintAmountTitle->setText("Glass Tint Amount");
    d.inspectorPrimaryVibrancy->contentView()->addSubview(d.tintAmountTitle);

    d.tintAmountReadout = std::make_shared<uiui::Label>();
    d.tintAmountReadout->setFont(uiui::Font::systemFont(13, uiui::FontWeight::Semibold));
    d.tintAmountReadout->setTextAlignment(uiui::TextAlignment::Right);
    d.inspectorSecondaryVibrancy->contentView()->addSubview(d.tintAmountReadout);

    d.tintAmountResetButton = std::make_shared<uiui::Button>(uiui::ButtonType::System);
    d.tintAmountResetButton->setTitle("Reset");
    d.tintAmountResetButton->setTitleFontSize(13);
    d.tintAmountResetButton->setTitleFontWeight(uiui::FontWeight::Semibold);
    d.tintAmountResetButton->setAction([weakShowcase](auto) {
        if (const auto owner = weakShowcase.lock()) {
            owner->applyGlassTintAmount(std::nullopt);
        }
    });
    d.inspectorPlatter->contentView()->addSubview(d.tintAmountResetButton);

    d.tintAmountSlider = std::make_shared<uiui::Slider>();
    d.tintAmountSlider->setMinimumValueImage(uiui::Image::systemNamed("circle"));
    d.tintAmountSlider->setMaximumValueImage(uiui::Image::systemNamed("circle.fill"));
    const std::weak_ptr<uiui::Slider> weakTintAmountSlider = d.tintAmountSlider;
    d.tintAmountSlider->setAction([weakShowcase, weakTintAmountSlider](auto) {
        const auto owner = weakShowcase.lock();
        const auto slider = weakTintAmountSlider.lock();
        if (owner && slider) {
            owner->applyGlassTintAmount(slider->value());
        }
    });
    d.inspectorPlatter->contentView()->addSubview(d.tintAmountSlider);
    d.showTintAmount();
    d.glassTintSubscription = uiui::detail::GlobalState::shared().observeGlassTintAmount([weakShowcase] {
        if (const auto owner = weakShowcase.lock()) {
            owner->impl_->showTintAmount();
        }
    });

    // Frosted section header capsules.
    constexpr std::array<const char *, 6> sectionTitles = {
        "LIQUID GLASS",
        "ADAPTIVE SYSTEM MATERIALS",
        "LIGHT SYSTEM MATERIALS",
        "DARK SYSTEM MATERIALS",
        "CLASSIC BLUR STYLES",
        "VIBRANCY HIERARCHY",
    };
    for (size_t i = 0; i < sectionTitles.size(); ++i) {
        auto badgeBlur = uiui::BlurEffect::effectWithStyle(uiui::BlurEffectStyle::SystemChromeMaterial);
        auto platter = std::make_shared<uiui::VisualEffectView>(badgeBlur, wallpaperGroup);
        platter->setContinuousCornerRadius(13.0);
        platter->setUserInteractionEnabled(false);
        auto vibrancy = std::make_shared<uiui::VisualEffectView>(
            uiui::VibrancyEffect::effectForBlurEffect(badgeBlur, uiui::VibrancyEffectStyle::Label)
        );
        vibrancy->setUserInteractionEnabled(false);
        auto caption = std::make_shared<uiui::Label>();
        caption->setFont(uiui::Font::systemFont(11, uiui::FontWeight::Semibold));
        caption->setText(sectionTitles[i]);
        vibrancy->contentView()->addSubview(caption);
        platter->contentView()->addSubview(vibrancy);
        d.scroll->addSubview(platter);
        d.badges[i] = {platter, vibrancy, caption};
    }

    // Section 1: Glass tiles + GlassContainerEffect merging stage.
    struct GlassSpec {
        const char *title;
        const char *subtitle;
        const char *symbol;
        uiui::GlassEffectStyle style;
        bool interactive;
    };

    constexpr std::array<GlassSpec, 4> glassSpecs = {{
        {"Regular", "GlassEffectStyle::Regular", "sparkles", uiui::GlassEffectStyle::Regular, false},
        {"Clear", "GlassEffectStyle::Clear", "drop.halffull", uiui::GlassEffectStyle::Clear, false},
        {"Interactive Regular", "Press & drag flex", "hand.tap", uiui::GlassEffectStyle::Regular, true},
        {"Interactive Clear", "Press & drag flex", "hand.tap", uiui::GlassEffectStyle::Clear, true},
    }};
    for (size_t i = 0; i < glassSpecs.size(); ++i) {
        auto effect = uiui::GlassEffect::effectWithStyle(glassSpecs[i].style);
        effect->setInteractive(glassSpecs[i].interactive);
        auto card = std::make_shared<uiui::VisualEffectView>(effect, wallpaperGroup);
        card->setUserInteractionEnabled(glassSpecs[i].interactive);

        auto icon = std::make_shared<uiui::ImageView>(uiui::Image::systemNamed(glassSpecs[i].symbol));
        icon->setContentGravity(ipr::ContentGravity::ResizeAspect);
        icon->setTintColor(uiui::Color::label());
        icon->setUserInteractionEnabled(false);
        card->contentView()->addSubview(icon);

        auto title = std::make_shared<uiui::Label>();
        title->setFont(uiui::Font::systemFont(14, uiui::FontWeight::Semibold));
        title->setTextColor(uiui::Color::label());
        title->setText(glassSpecs[i].title);
        card->contentView()->addSubview(title);

        auto subtitle = std::make_shared<uiui::Label>();
        subtitle->setFont(uiui::Font::systemFont(11, uiui::FontWeight::Regular));
        subtitle->setTextColor(uiui::Color::secondaryLabel());
        subtitle->setText(glassSpecs[i].subtitle);
        card->contentView()->addSubview(subtitle);

        d.scroll->addSubview(card);
        d.glassTiles[i] = {card, icon, title, subtitle};
    }

    d.glassContainer = std::make_shared<uiui::VisualEffectView>(
        uiui::GlassContainerEffect::effectWithSpacing(d.glassSpacing), wallpaperGroup
    );
    d.scroll->addSubview(d.glassContainer);

    constexpr std::array<std::pair<const char *, uiui::GlassEffectStyle>, 3> containerSpecs = {{
        {"Regular A", uiui::GlassEffectStyle::Regular},
        {"Regular B", uiui::GlassEffectStyle::Regular},
        {"Clear", uiui::GlassEffectStyle::Clear},
    }};
    for (size_t i = 0; i < containerSpecs.size(); ++i) {
        auto effect = uiui::GlassEffect::effectWithStyle(containerSpecs[i].second);
        effect->setInteractive(true);
        auto pill = std::make_shared<uiui::VisualEffectView>(effect);
        auto caption = std::make_shared<uiui::Label>();
        caption->setFont(uiui::Font::systemFont(14, uiui::FontWeight::Semibold));
        caption->setTextColor(uiui::Color::label());
        caption->setTextAlignment(uiui::TextAlignment::Center);
        caption->setText(containerSpecs[i].first);
        pill->contentView()->addSubview(caption);
        d.glassContainer->contentView()->addSubview(pill);
        d.containerPills[i] = {pill, caption};
    }

    // Helper for System Material tiles (Adaptive, Light, Dark).
    const auto makeSystemTile = [&](const char *titleText,
                                    const char *subtitleText,
                                    uiui::BlurEffectStyle style) -> Impl::SystemMaterialTile {
        auto blur = uiui::BlurEffect::effectWithStyle(style);
        auto card = std::make_shared<uiui::VisualEffectView>(blur, wallpaperGroup);
        card->setUserInteractionEnabled(false);

        auto titleVibrancy = std::make_shared<uiui::VisualEffectView>(
            uiui::VibrancyEffect::effectForBlurEffect(blur, uiui::VibrancyEffectStyle::Label)
        );
        titleVibrancy->setUserInteractionEnabled(false);
        auto title = std::make_shared<uiui::Label>();
        title->setFont(uiui::Font::systemFont(14, uiui::FontWeight::Semibold));
        title->setText(titleText);
        titleVibrancy->contentView()->addSubview(title);
        card->contentView()->addSubview(titleVibrancy);

        auto subtitleVibrancy = std::make_shared<uiui::VisualEffectView>(
            uiui::VibrancyEffect::effectForBlurEffect(blur, uiui::VibrancyEffectStyle::SecondaryLabel)
        );
        subtitleVibrancy->setUserInteractionEnabled(false);
        auto subtitle = std::make_shared<uiui::Label>();
        subtitle->setFont(uiui::Font::systemFont(11, uiui::FontWeight::Regular));
        subtitle->setText(subtitleText);
        subtitleVibrancy->contentView()->addSubview(subtitle);
        card->contentView()->addSubview(subtitleVibrancy);

        auto fillVibrancy = std::make_shared<uiui::VisualEffectView>(
            uiui::VibrancyEffect::effectForBlurEffect(blur, uiui::VibrancyEffectStyle::Fill)
        );
        fillVibrancy->setUserInteractionEnabled(false);
        auto accentBar = std::make_shared<uiui::View>();
        accentBar->setBackgroundColor(uiui::Color::white());
        accentBar->layer()->setCornerRadius(2.0);
        accentBar->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        fillVibrancy->contentView()->addSubview(accentBar);
        card->contentView()->addSubview(fillVibrancy);

        d.scroll->addSubview(card);
        return {card, titleVibrancy, title, subtitleVibrancy, subtitle, fillVibrancy, accentBar};
    };

    // Section 2: Adaptive System Materials (5 styles).
    constexpr std::array<std::tuple<const char *, const char *, uiui::BlurEffectStyle>, 5> adaptiveSpecs = {{
        {"Ultra Thin", "systemUltraThinMaterial", uiui::BlurEffectStyle::SystemUltraThinMaterial},
        {"Thin", "systemThinMaterial", uiui::BlurEffectStyle::SystemThinMaterial},
        {"Regular", "systemMaterial", uiui::BlurEffectStyle::SystemMaterial},
        {"Thick", "systemThickMaterial", uiui::BlurEffectStyle::SystemThickMaterial},
        {"Chrome", "systemChromeMaterial", uiui::BlurEffectStyle::SystemChromeMaterial},
    }};
    for (size_t i = 0; i < adaptiveSpecs.size(); ++i) {
        const auto &[t, s, st] = adaptiveSpecs[i];
        d.adaptiveTiles[i] = makeSystemTile(t, s, st);
    }

    // Section 3: Light System Materials (5 styles).
    constexpr std::array<std::tuple<const char *, const char *, uiui::BlurEffectStyle>, 5> lightSpecs = {{
        {"Ultra Thin Light",
         "systemUltraThinMaterialLight",
         uiui::BlurEffectStyle::SystemUltraThinMaterialLight},
        {"Thin Light", "systemThinMaterialLight", uiui::BlurEffectStyle::SystemThinMaterialLight},
        {"Regular Light", "systemMaterialLight", uiui::BlurEffectStyle::SystemMaterialLight},
        {"Thick Light", "systemThickMaterialLight", uiui::BlurEffectStyle::SystemThickMaterialLight},
        {"Chrome Light", "systemChromeMaterialLight", uiui::BlurEffectStyle::SystemChromeMaterialLight},
    }};
    for (size_t i = 0; i < lightSpecs.size(); ++i) {
        const auto &[t, s, st] = lightSpecs[i];
        d.lightTiles[i] = makeSystemTile(t, s, st);
    }

    // Section 4: Dark System Materials (5 styles).
    constexpr std::array<std::tuple<const char *, const char *, uiui::BlurEffectStyle>, 5> darkSpecs = {{
        {"Ultra Thin Dark",
         "systemUltraThinMaterialDark",
         uiui::BlurEffectStyle::SystemUltraThinMaterialDark},
        {"Thin Dark", "systemThinMaterialDark", uiui::BlurEffectStyle::SystemThinMaterialDark},
        {"Regular Dark", "systemMaterialDark", uiui::BlurEffectStyle::SystemMaterialDark},
        {"Thick Dark", "systemThickMaterialDark", uiui::BlurEffectStyle::SystemThickMaterialDark},
        {"Chrome Dark", "systemChromeMaterialDark", uiui::BlurEffectStyle::SystemChromeMaterialDark},
    }};
    for (size_t i = 0; i < darkSpecs.size(); ++i) {
        const auto &[t, s, st] = darkSpecs[i];
        d.darkTiles[i] = makeSystemTile(t, s, st);
    }

    // Section 5: Classic Blur Styles (5 styles).
    struct ClassicSpec {
        const char *title;
        const char *subtitle;
        uiui::BlurEffectStyle style;
        int tone; // -1 pinned dark ink on light blur, +1 pinned light ink on dark blur, 0 adaptive
    };

    constexpr std::array<ClassicSpec, 5> classicSpecs = {{
        {"Extra Light", "extraLight", uiui::BlurEffectStyle::ExtraLight, -1},
        {"Light", "light", uiui::BlurEffectStyle::Light, -1},
        {"Dark", "dark", uiui::BlurEffectStyle::Dark, +1},
        {"Regular", "regular", uiui::BlurEffectStyle::Regular, 0},
        {"Prominent", "prominent", uiui::BlurEffectStyle::Prominent, 0},
    }};
    for (size_t i = 0; i < classicSpecs.size(); ++i) {
        auto blur = uiui::BlurEffect::effectWithStyle(classicSpecs[i].style);
        auto card = std::make_shared<uiui::VisualEffectView>(blur, wallpaperGroup);
        card->setUserInteractionEnabled(false);

        auto title = std::make_shared<uiui::Label>();
        title->setFont(uiui::Font::systemFont(14, uiui::FontWeight::Semibold));
        if (classicSpecs[i].tone < 0) {
            title->setTextColor(uiui::Color::withWhite(0.08f, 0.92f));
        } else if (classicSpecs[i].tone > 0) {
            title->setTextColor(uiui::Color::withWhite(1.0f, 0.94f));
        } else {
            title->setTextColor(uiui::Color::label());
        }
        title->setText(classicSpecs[i].title);
        card->contentView()->addSubview(title);

        auto subtitleVibrancy =
            std::make_shared<uiui::VisualEffectView>(uiui::VibrancyEffect::effectForBlurEffect(blur));
        subtitleVibrancy->setUserInteractionEnabled(false);
        auto subtitle = std::make_shared<uiui::Label>();
        subtitle->setFont(uiui::Font::systemFont(11, uiui::FontWeight::Regular));
        subtitle->setText(classicSpecs[i].subtitle);
        subtitleVibrancy->contentView()->addSubview(subtitle);
        card->contentView()->addSubview(subtitleVibrancy);

        d.scroll->addSubview(card);
        d.classicTiles[i] = {card, title, subtitleVibrancy, subtitle};
    }

    // Section 6: Vibrancy Hierarchy (all 8 VibrancyEffectStyle values).
    auto vibrancyBlur = uiui::BlurEffect::effectWithStyle(uiui::BlurEffectStyle::SystemMaterial);
    d.vibrancyPlatter = std::make_shared<uiui::VisualEffectView>(vibrancyBlur, wallpaperGroup);
    d.vibrancyPlatter->setUserInteractionEnabled(false);
    d.scroll->addSubview(d.vibrancyPlatter);

    struct VibrancyRowSpec {
        const char *title;
        const char *apiName;
        uiui::VibrancyEffectStyle style;
        uiui::FontWeight weight;
    };

    constexpr std::array<VibrancyRowSpec, 4> textRowSpecs = {{
        {"Primary Label", ".label", uiui::VibrancyEffectStyle::Label, uiui::FontWeight::Semibold},
        {"Secondary Label",
         ".secondaryLabel",
         uiui::VibrancyEffectStyle::SecondaryLabel,
         uiui::FontWeight::Medium},
        {"Tertiary Label",
         ".tertiaryLabel",
         uiui::VibrancyEffectStyle::TertiaryLabel,
         uiui::FontWeight::Regular},
        {"Quaternary Label",
         ".quaternaryLabel",
         uiui::VibrancyEffectStyle::QuaternaryLabel,
         uiui::FontWeight::Regular},
    }};
    for (size_t i = 0; i < textRowSpecs.size(); ++i) {
        auto vibrancy = std::make_shared<uiui::VisualEffectView>(
            uiui::VibrancyEffect::effectForBlurEffect(vibrancyBlur, textRowSpecs[i].style)
        );
        vibrancy->setUserInteractionEnabled(false);

        auto rowTitle = std::make_shared<uiui::Label>();
        rowTitle->setFont(uiui::Font::systemFont(15, textRowSpecs[i].weight));
        rowTitle->setText(textRowSpecs[i].title);
        vibrancy->contentView()->addSubview(rowTitle);

        auto apiName = std::make_shared<uiui::Label>();
        apiName->setFont(uiui::Font::systemFont(12, uiui::FontWeight::Regular));
        apiName->setTextAlignment(uiui::TextAlignment::Right);
        apiName->setText(textRowSpecs[i].apiName);
        vibrancy->contentView()->addSubview(apiName);

        d.vibrancyPlatter->contentView()->addSubview(vibrancy);
        d.vibrancyTextRows[i] = {vibrancy, rowTitle, apiName};
    }

    d.separatorVibrancy = std::make_shared<uiui::VisualEffectView>(
        uiui::VibrancyEffect::effectForBlurEffect(vibrancyBlur, uiui::VibrancyEffectStyle::Separator)
    );
    d.separatorVibrancy->setUserInteractionEnabled(false);
    d.separatorLabel = std::make_shared<uiui::Label>();
    d.separatorLabel->setFont(uiui::Font::systemFont(12, uiui::FontWeight::Medium));
    d.separatorLabel->setText("Separator (.separator)");
    d.separatorVibrancy->contentView()->addSubview(d.separatorLabel);
    d.separatorLine = std::make_shared<uiui::View>();
    d.separatorLine->setBackgroundColor(uiui::Color::white());
    d.separatorVibrancy->contentView()->addSubview(d.separatorLine);
    d.vibrancyPlatter->contentView()->addSubview(d.separatorVibrancy);

    constexpr std::array<std::pair<const char *, uiui::VibrancyEffectStyle>, 3> fillSpecs = {{
        {"Fill", uiui::VibrancyEffectStyle::Fill},
        {"Secondary Fill", uiui::VibrancyEffectStyle::SecondaryFill},
        {"Tertiary Fill", uiui::VibrancyEffectStyle::TertiaryFill},
    }};
    for (size_t i = 0; i < fillSpecs.size(); ++i) {
        auto fillVibrancy = std::make_shared<uiui::VisualEffectView>(
            uiui::VibrancyEffect::effectForBlurEffect(vibrancyBlur, fillSpecs[i].second)
        );
        fillVibrancy->setUserInteractionEnabled(false);
        auto swatch = std::make_shared<uiui::View>();
        swatch->setBackgroundColor(uiui::Color::white());
        swatch->layer()->setCornerRadius(10.0);
        swatch->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        fillVibrancy->contentView()->addSubview(swatch);
        d.vibrancyPlatter->contentView()->addSubview(fillVibrancy);

        auto labelVibrancy = std::make_shared<uiui::VisualEffectView>(
            uiui::VibrancyEffect::effectForBlurEffect(vibrancyBlur, uiui::VibrancyEffectStyle::Label)
        );
        labelVibrancy->setUserInteractionEnabled(false);
        auto caption = std::make_shared<uiui::Label>();
        caption->setFont(uiui::Font::systemFont(12, uiui::FontWeight::Semibold));
        caption->setTextAlignment(uiui::TextAlignment::Center);
        caption->setText(fillSpecs[i].first);
        labelVibrancy->contentView()->addSubview(caption);
        d.vibrancyPlatter->contentView()->addSubview(labelVibrancy);

        d.vibrancyFills[i] = {fillVibrancy, swatch, labelVibrancy, caption};
    }

    showcase->applyBlockCornerRadius(d.blockCornerRadius);
    return showcase;
}

const std::shared_ptr<uiui::ScrollView> &VisualEffectShowcaseView::scrollView() const {
    return impl_->scroll;
}

const std::shared_ptr<uiui::Slider> &VisualEffectShowcaseView::cornerRadiusSlider() const {
    return impl_->cornerRadiusSlider;
}

const std::shared_ptr<uiui::Slider> &VisualEffectShowcaseView::spacingSlider() const {
    return impl_->spacingSlider;
}

const std::shared_ptr<uiui::Slider> &VisualEffectShowcaseView::tintAmountSlider() const {
    return impl_->tintAmountSlider;
}

const std::shared_ptr<uiui::SegmentedControl> &VisualEffectShowcaseView::wallpaperPicker() const {
    return impl_->wallpaperPicker;
}

double VisualEffectShowcaseView::blockCornerRadius() const {
    return impl_->blockCornerRadius;
}

void VisualEffectShowcaseView::applyBlockCornerRadius(double radius) {
    auto &d = *impl_;
    d.blockCornerRadius = std::clamp(radius, 0.0, 34.0);
    d.radiusReadout->setText(std::to_string(static_cast<int>(std::round(d.blockCornerRadius))) + " pt");
    for (const auto &tile : d.glassTiles) {
        tile.card->setContinuousCornerRadius(d.blockCornerRadius);
    }
    const double pillRadius = std::min(d.blockCornerRadius, 26.0);
    for (const auto &pill : d.containerPills) {
        pill.pill->setContinuousCornerRadius(pillRadius);
    }
    for (const auto *group : {&d.adaptiveTiles, &d.lightTiles, &d.darkTiles}) {
        for (const auto &tile : *group) {
            tile.card->setContinuousCornerRadius(d.blockCornerRadius);
        }
    }
    for (const auto &tile : d.classicTiles) {
        tile.card->setContinuousCornerRadius(d.blockCornerRadius);
    }
    d.vibrancyPlatter->setContinuousCornerRadius(d.blockCornerRadius);
}

void VisualEffectShowcaseView::applyGlassSpacing(double spacing) {
    auto &d = *impl_;
    d.glassSpacing = std::clamp(spacing, 0.0, 44.0);
    d.spacingReadout->setText(std::to_string(static_cast<int>(std::round(d.glassSpacing))) + " pt");
    d.glassContainer->setEffect(uiui::GlassContainerEffect::effectWithSpacing(d.glassSpacing));
}

void VisualEffectShowcaseView::applyGlassTintAmount(std::optional<double> amount) {
    auto &d = *impl_;
    d.tintAmountOverride = amount ? std::optional(std::clamp(*amount, 0.0, 1.0)) : std::nullopt;
    for (const auto &tile : d.glassTiles) {
        tile.card->setGlassTintAmountOverride(d.tintAmountOverride);
    }
    // The container draws its pills' glass.
    d.glassContainer->setGlassTintAmountOverride(d.tintAmountOverride);
    d.showTintAmount();
}

void VisualEffectShowcaseView::safeAreaInsetsDidChange() {
    uiui::View::safeAreaInsetsDidChange();
    setNeedsLayout();
}

void VisualEffectShowcaseView::layoutSubviews() {
    uiui::View::layoutSubviews();
    auto &d = *impl_;
    const auto size = bounds().size;
    const auto safe = safeAreaInsets();
    const double safeLeft = safe.left;
    const double safeRight = safe.right;
    const double safeSpan = std::max(0.0, size.width - safeLeft - safeRight);

    d.wallpaper->setFrame({safeLeft, 0.0, safeSpan, size.height});
    d.scroll->setFrame({0.0, 0.0, size.width, size.height});

    const double sidePadding = safeSpan >= 640.0 ? 24.0 : 16.0;
    const double availableWidth = std::max(200.0, safeSpan - sidePadding * 2.0);
    const double contentWidth = std::min(880.0, availableWidth);
    const double startX = std::round(safeLeft + (safeSpan - contentWidth) * 0.5);
    constexpr double gridGap = 12.0;
    const size_t glassColumns = contentWidth >= 620.0 ? 4 : 2;
    const size_t materialColumns = contentWidth >= 620.0 ? 3 : 2;

    double y = 16.0;

    // Inspector platter.
    constexpr double inspectorHeight = 278.0;
    d.inspectorPlatter->setFrame({startX, y, contentWidth, inspectorHeight});
    d.inspectorPrimaryVibrancy->setFrame({0.0, 0.0, contentWidth, inspectorHeight});
    d.inspectorSecondaryVibrancy->setFrame({0.0, 0.0, contentWidth, inspectorHeight});
    const double inspectorInner = std::max(80.0, contentWidth - 36.0);
    d.wallpaperHeading->setFrame({18.0, 14.0, inspectorInner, 16.0});
    d.wallpaperPicker->setFrame({18.0, 34.0, inspectorInner, 32.0});
    d.radiusTitle->setFrame({18.0, 80.0, std::max(40.0, inspectorInner - 68.0), 18.0});
    d.radiusReadout->setFrame({18.0 + inspectorInner - 64.0, 80.0, 64.0, 18.0});
    d.cornerRadiusSlider->setFrame({18.0, 102.0, inspectorInner, 32.0});
    d.spacingTitle->setFrame({18.0, 144.0, std::max(40.0, inspectorInner - 68.0), 18.0});
    d.spacingReadout->setFrame({18.0 + inspectorInner - 64.0, 144.0, 64.0, 18.0});
    d.spacingSlider->setFrame({18.0, 166.0, inspectorInner, 32.0});
    d.tintAmountTitle->setFrame({18.0, 208.0, std::max(40.0, inspectorInner - 116.0), 18.0});
    d.tintAmountResetButton->setFrame({18.0 + inspectorInner - 112.0, 202.0, 60.0, 30.0});
    d.tintAmountReadout->setFrame({18.0 + inspectorInner - 64.0, 208.0, 64.0, 18.0});
    d.tintAmountSlider->setFrame({18.0, 230.0, inspectorInner, 32.0});
    y += inspectorHeight + 24.0;

    const auto layoutBadge = [&](size_t index) {
        const auto &badge = d.badges[index];
        const auto measured = badge.label->sizeThatFits({contentWidth - 24.0, 26.0});
        const double badgeWidth = std::min(contentWidth, std::ceil(measured.width) + 24.0);
        badge.platter->setFrame({startX, y, badgeWidth, 26.0});
        badge.vibrancy->setFrame({0.0, 0.0, badgeWidth, 26.0});
        badge.label->setFrame({12.0, 0.0, std::max(0.0, badgeWidth - 24.0), 26.0});
        y += 26.0 + 10.0;
    };

    // Section 1: Glass.
    layoutBadge(0);
    {
        constexpr double glassTileHeight = 88.0;
        const double tileWidth = std::floor(
            (contentWidth - gridGap * static_cast<double>(glassColumns - 1)) /
            static_cast<double>(glassColumns)
        );
        for (size_t i = 0; i < d.glassTiles.size(); ++i) {
            const size_t col = i % glassColumns;
            const size_t row = i / glassColumns;
            const double tx = startX + static_cast<double>(col) * (tileWidth + gridGap);
            const double ty = y + static_cast<double>(row) * (glassTileHeight + gridGap);
            d.glassTiles[i].card->setFrame({tx, ty, tileWidth, glassTileHeight});
            d.glassTiles[i].icon->setFrame({14.0, 14.0, 18.0, 18.0});
            const double textWidth = std::max(24.0, tileWidth - 28.0);
            d.glassTiles[i].title->setFrame({14.0, 38.0, textWidth, 18.0});
            d.glassTiles[i].subtitle->setFrame({14.0, 58.0, textWidth, 15.0});
        }
        const size_t rows = (d.glassTiles.size() + glassColumns - 1) / glassColumns;
        y += static_cast<double>(rows) * glassTileHeight + static_cast<double>(rows - 1) * gridGap + gridGap;

        constexpr double stageHeight = 80.0;
        d.glassContainer->setFrame({startX, y, contentWidth, stageHeight});
        constexpr double pillHeight = 52.0;
        constexpr double mergeGap = 10.0;
        constexpr double clearGap = 16.0;
        const double pillWidth =
            std::min(156.0, std::max(80.0, std::floor((contentWidth - mergeGap - clearGap - 24.0) / 3.0)));
        const double totalPillsWidth = pillWidth * 3.0 + mergeGap + clearGap;
        const double pillStartX = std::round((contentWidth - totalPillsWidth) * 0.5);
        const double pillY = std::round((stageHeight - pillHeight) * 0.5);
        const std::array<double, 3> pillX = {
            pillStartX,
            pillStartX + pillWidth + mergeGap,
            pillStartX + pillWidth * 2.0 + mergeGap + clearGap,
        };
        for (size_t i = 0; i < d.containerPills.size(); ++i) {
            d.containerPills[i].pill->setFrame({pillX[i], pillY, pillWidth, pillHeight});
            d.containerPills[i].label->setFrame({8.0, 0.0, std::max(0.0, pillWidth - 16.0), pillHeight});
        }
        y += stageHeight + 24.0;
    }

    // Helper for System Material grids (Sections 2, 3, 4).
    const auto layoutSystemGrid = [&](size_t badgeIndex,
                                      const std::array<Impl::SystemMaterialTile, 5> &tiles) {
        layoutBadge(badgeIndex);
        constexpr double tileHeight = 82.0;
        const double tileWidth = std::floor(
            (contentWidth - gridGap * static_cast<double>(materialColumns - 1)) /
            static_cast<double>(materialColumns)
        );
        for (size_t i = 0; i < tiles.size(); ++i) {
            const size_t col = i % materialColumns;
            const size_t row = i / materialColumns;
            const double tx = startX + static_cast<double>(col) * (tileWidth + gridGap);
            const double ty = y + static_cast<double>(row) * (tileHeight + gridGap);
            const auto &tile = tiles[i];
            tile.card->setFrame({tx, ty, tileWidth, tileHeight});
            tile.titleVibrancy->setFrame({0.0, 0.0, tileWidth, tileHeight});
            tile.subtitleVibrancy->setFrame({0.0, 0.0, tileWidth, tileHeight});
            tile.fillVibrancy->setFrame({0.0, 0.0, tileWidth, tileHeight});
            const double textWidth = std::max(24.0, tileWidth - 28.0);
            tile.title->setFrame({14.0, 14.0, textWidth, 18.0});
            tile.subtitle->setFrame({14.0, 35.0, textWidth, 15.0});
            tile.accentBar->setFrame({14.0, 62.0, std::min(72.0, textWidth), 4.0});
        }
        const size_t rows = (tiles.size() + materialColumns - 1) / materialColumns;
        y += static_cast<double>(rows) * tileHeight + static_cast<double>(rows - 1) * gridGap + 24.0;
    };

    layoutSystemGrid(1, d.adaptiveTiles);
    layoutSystemGrid(2, d.lightTiles);
    layoutSystemGrid(3, d.darkTiles);

    // Section 5: Classic Blur Styles.
    layoutBadge(4);
    {
        constexpr double tileHeight = 72.0;
        const double tileWidth = std::floor(
            (contentWidth - gridGap * static_cast<double>(materialColumns - 1)) /
            static_cast<double>(materialColumns)
        );
        for (size_t i = 0; i < d.classicTiles.size(); ++i) {
            const size_t col = i % materialColumns;
            const size_t row = i / materialColumns;
            const double tx = startX + static_cast<double>(col) * (tileWidth + gridGap);
            const double ty = y + static_cast<double>(row) * (tileHeight + gridGap);
            const auto &tile = d.classicTiles[i];
            tile.card->setFrame({tx, ty, tileWidth, tileHeight});
            tile.subtitleVibrancy->setFrame({0.0, 0.0, tileWidth, tileHeight});
            const double textWidth = std::max(24.0, tileWidth - 28.0);
            tile.title->setFrame({14.0, 15.0, textWidth, 18.0});
            tile.subtitle->setFrame({14.0, 38.0, textWidth, 15.0});
        }
        const size_t rows = (d.classicTiles.size() + materialColumns - 1) / materialColumns;
        y += static_cast<double>(rows) * tileHeight + static_cast<double>(rows - 1) * gridGap + 24.0;
    }

    // Section 6: Vibrancy Hierarchy platter.
    layoutBadge(5);
    {
        constexpr double platterHeight = 248.0;
        d.vibrancyPlatter->setFrame({startX, y, contentWidth, platterHeight});
        const double innerWidth = std::max(80.0, contentWidth - 36.0);
        for (size_t i = 0; i < d.vibrancyTextRows.size(); ++i) {
            const double ry = 14.0 + static_cast<double>(i) * 34.0;
            d.vibrancyTextRows[i].vibrancy->setFrame({18.0, ry, innerWidth, 28.0});
            const double apiWidth = std::min(132.0, innerWidth * 0.42);
            d.vibrancyTextRows[i].title->setFrame(
                {0.0, 0.0, std::max(20.0, innerWidth - apiWidth - 8.0), 28.0}
            );
            d.vibrancyTextRows[i].apiName->setFrame({innerWidth - apiWidth, 0.0, apiWidth, 28.0});
        }

        d.separatorVibrancy->setFrame({18.0, 152.0, innerWidth, 24.0});
        const auto sepSize = d.separatorLabel->sizeThatFits({innerWidth * 0.6, 24.0});
        const double sepLabelWidth = std::min(innerWidth - 24.0, std::ceil(sepSize.width) + 8.0);
        d.separatorLabel->setFrame({0.0, 0.0, sepLabelWidth, 24.0});
        d.separatorLine->setFrame(
            {sepLabelWidth + 8.0, 12.0, std::max(12.0, innerWidth - sepLabelWidth - 8.0), 1.0}
        );

        constexpr double swatchGap = 10.0;
        const double swatchWidth = std::floor((innerWidth - swatchGap * 2.0) / 3.0);
        for (size_t i = 0; i < d.vibrancyFills.size(); ++i) {
            const double sx = 18.0 + static_cast<double>(i) * (swatchWidth + swatchGap);
            d.vibrancyFills[i].fillVibrancy->setFrame({sx, 186.0, swatchWidth, 44.0});
            d.vibrancyFills[i].swatch->setFrame({0.0, 0.0, swatchWidth, 44.0});
            d.vibrancyFills[i].labelVibrancy->setFrame({sx, 186.0, swatchWidth, 44.0});
            d.vibrancyFills[i].caption->setFrame({6.0, 0.0, std::max(0.0, swatchWidth - 12.0), 44.0});
        }
        y += platterHeight + 28.0;
    }

    d.scroll->setContentSize({size.width, y});
}

std::shared_ptr<GalleryScene> GalleryScene::create() {
    auto scene = std::make_shared<GalleryScene>();
    scene->configure();
    return scene;
}

size_t GalleryScene::selectedIndex() const {
    return selectedIndex_;
}

std::shared_ptr<uiui::View> GalleryScene::preview() const {
    return preview_;
}

void GalleryScene::configure() {
    setBackgroundColor(uiui::Color::systemBackground());
    sidebar_ = std::make_shared<uiui::View>();
    sidebar_->setBackgroundColor(uiui::Color::secondarySystemBackground());
    addSubview(sidebar_);
    heading_ = label("COMPONENTS", {180, 24}, 11, true);
    sidebar_->addSubview(heading_);
    sidebarScroll_ = std::make_shared<uiui::ScrollView>();
    sidebarScroll_->setAlwaysBounceVertical(true);
    sidebar_->addSubview(sidebarScroll_);
    std::weak_ptr<GalleryScene> weak = std::static_pointer_cast<GalleryScene>(shared_from_this());
    for (size_t index = 0; index < items_.size(); ++index) {
        auto item = button(names[index], 186);
        item->setAction([weak, index](auto) {
            if (auto scene = weak.lock()) {
                scene->selectComponent(index);
            }
        });
        sidebarScroll_->addSubview(item);
        items_[index] = item;
    }
    title_ = label("", {480, 36}, 24, true);
    detail_ = label("", {640, 44}, 13, false, 0);
    addSubview(title_);
    addSubview(detail_);
    reset_ = button("Reset Preview", 130);
    reset_->setAction([weak](auto) {
        if (auto scene = weak.lock()) {
            scene->selectComponent(scene->selectedIndex());
        }
    });
    addSubview(reset_);
    selectComponent(0);
}

void GalleryScene::selectComponent(size_t index) {
    if (index >= names.size()) {
        return;
    }
    if (preview_) {
        preview_->removeFromSuperview();
    }
    selectedIndex_ = index;
    preview_ = makeGalleryPreview(index);
    preview_->setClipsToBounds(true);
    addSubview(preview_);
    for (size_t item = 0; item < items_.size(); ++item) {
        items_[item]->setSelected(item == index);
    }
    title_->setText(std::string(names[index]));
    detail_->setText(std::string(descriptions[index]));
    setNeedsLayout();
}

void GalleryScene::layoutSubviews() {
    const auto size = bounds().size;
    sidebar_->setFrame({0, 0, 210, size.height});
    heading_->setFrame({24, 24, 180, 24});
    sidebarScroll_->setFrame({0, 60, 210, std::max(0.0, size.height - 60)});
    for (size_t index = 0; index < items_.size(); ++index) {
        items_[index]->setFrame({12, index * 50.0, 186, 44});
    }
    sidebarScroll_->setContentSize({210, items_.size() * 50.0 + 12});
    title_->setFrame({234, 26, 480, 36});
    detail_->setFrame({234, 76, 640, 44});
    reset_->setFrame({size.width - 154, 22, 130, 44});
    preview_->setFrame({226, 128, std::max(0.0, size.width - 242), std::max(0.0, size.height - 144)});
}

size_t galleryComponentCount() {
    return names.size();
}

std::string_view galleryComponentName(size_t index) {
    return names.at(index);
}

std::string_view galleryComponentDescription(size_t index) {
    return descriptions.at(index);
}

std::shared_ptr<uiui::View> makeGalleryPreview(size_t index) {
    if (index >= names.size()) {
        return nullptr;
    }
    std::shared_ptr<uiui::View> preview;
    switch (index) {
        case 0:
            preview = TabBarDemoScene::create();
            break;
        case 1:
            preview = makeSegmentedControlDemo();
            break;
        case 2: {
            preview = std::make_shared<uiui::View>();
            preview->setBackgroundColor({.18, .2, .26, 1});
            for (int i = 0; i < 4; ++i) {
                auto control = std::make_shared<uiui::Switch>();
                control->setFrame({90.0 + i * 130, 180, 63, 28});
                control->setOn(i % 2 != 0);
                control->setEnabled(i < 2);
                preview->addSubview(control);
            }
            break;
        }
        case 3:
            preview = makeLiquidLensDemo();
            break;
        case 4:
            preview = makeFlexDemo();
            break;
        case 7:
            preview = makeButtonDemo();
            break;
        case 8:
            preview = makeTextDemo();
            break;
        case 9:
            preview = makeScrollViewDemo();
            break;
        case 10:
            preview = NavigationDemo::create();
            break;
        case 11:
            preview = makeCollectionViewDemo();
            break;
        case 12:
            preview = makeAlertDemo();
            break;
        case 13:
            preview = SliderStandalonePreview::create();
            break;
        case 14:
            preview = VisualEffectShowcaseView::create();
            break;
        case 15:
            preview = ProgressStandalonePreview::create();
            break;
        case 16:
            preview = ActivityStandalonePreview::create();
            break;
        case 17:
            preview = StepperStandalonePreview::create();
            break;
        case 18:
            preview = PageControlStandalonePreview::create();
            break;
        case 19:
            preview = makePointerDemo();
            break;
        case 20:
            preview = makePickerViewDemo();
            break;
        case 21:
            preview = makeContextMenuDemo();
            break;
        default:
            preview = makeFoundationScene(index == 5);
            break;
    }
    return preview;
}
