//
//  Created by ktiays on 2026/11/14.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "KitGallery/Darwin/KitGallery/Components/Pointer/PointerDemo.h"
#include "KitGallery/Darwin/KitGallery/Gallery/Text/GalleryLabel.h"
#include "UiUi/Application/Window.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Events/EventDispatcher.h"
#include "UiUi/Events/Timer/Timer.h"
#include "UiUi/Gestures/PinchGestureRecognizer/PinchGestureRecognizer.h"
#include "UiUi/Gestures/RotationGestureRecognizer/RotationGestureRecognizer.h"
#include "UiUi/Images/Image.h"
#include "UiUi/Interactions/PointerInteraction/PointerInteraction.h"
#include "UiUi/Interactions/TargetedPreview/TargetedPreview.h"
#include "UiUi/Menus/Action/Action.h"
#include "UiUi/Menus/ContextMenuConfiguration/ContextMenuConfiguration.h"
#include "UiUi/Menus/ContextMenuInteraction/ContextMenuInteraction.h"
#include "UiUi/Menus/Menu/Menu.h"
#include "UiUi/Views/BarButtonItem/BarButtonItem.h"
#include "UiUi/Views/Button/Button.h"
#include "UiUi/Views/NavigationBar/NavigationBar.h"
#include "UiUi/Views/NavigationItem/NavigationItem.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include "UiUi/Views/SegmentedControl/SegmentedControl.h"
#include "UiUi/Views/Switch/Switch.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace uiui;

namespace {
constexpr double margin = 20;
constexpr double spacing = 12;
constexpr double headerHeight = 22;
constexpr double tileSize = 88;

// The style a tile's pointer interaction answers.
enum class TileStyle {
    Automatic,
    Highlight,
    Lift,
    HoverOverlay,
    HoverShadow,
    HoverUnderlay,
    RoundedRectShape,
    Hidden,
};

std::string_view tileTitle(TileStyle style) {
    switch (style) {
        case TileStyle::Automatic:
            return "Automatic";
        case TileStyle::Highlight:
            return "Highlight";
        case TileStyle::Lift:
            return "Lift";
        case TileStyle::HoverOverlay:
            return "Hover";
        case TileStyle::HoverShadow:
            return "Hover + Shadow";
        case TileStyle::HoverUnderlay:
            return "Hover Underlay";
        case TileStyle::RoundedRectShape:
            return "Shape";
        case TileStyle::Hidden:
            return "Hidden";
    }
    return "";
}

Color tileColor(TileStyle style) {
    switch (style) {
        case TileStyle::Automatic:
            return Color::systemBlue();
        case TileStyle::Highlight:
            return Color::systemTeal();
        case TileStyle::Lift:
            return Color::systemOrange();
        case TileStyle::HoverOverlay:
            return Color::systemPurple();
        case TileStyle::HoverShadow:
            return Color::systemPink();
        case TileStyle::HoverUnderlay:
            return Color::systemIndigo();
        case TileStyle::RoundedRectShape:
            return Color::systemGreen();
        case TileStyle::Hidden:
            return Color::systemYellow();
    }
    return Color::systemBlue();
}

// Fades a caption in while the pointer is over the region, through the interaction's animator.
void fadeCaption(PointerInteractionAnimator &animator, const std::weak_ptr<Label> &caption, double alpha) {
    animator.addAnimations([caption, alpha] {
        if (const auto label = caption.lock()) {
            label->setAlpha(alpha);
        }
    });
}

// A tile's delegate: the whole view is one region (the default region) with the tile's style.
class TileDelegate final : public PointerInteractionDelegate {
    public:
    TileDelegate(TileStyle style, std::weak_ptr<Label> caption)
        : style_(style), caption_(std::move(caption)) {}

    std::optional<PointerStyle>
    styleForRegion(PointerInteraction &interaction, const std::shared_ptr<PointerRegion> &region) override {
        const auto view = interaction.view();
        if (!view) {
            return std::nullopt;
        }
        TargetedPreview preview(view);
        switch (style_) {
            case TileStyle::Automatic:
                return PointerStyle::styleWithEffect(PointerEffect::effectWithPreview(preview));
            case TileStyle::Highlight:
                return PointerStyle::styleWithEffect(PointerHighlightEffect::effectWithPreview(preview));
            case TileStyle::Lift:
                return PointerStyle::styleWithEffect(PointerLiftEffect::effectWithPreview(preview));
            case TileStyle::HoverOverlay: {
                auto effect = PointerHoverEffect::effectWithPreview(preview);
                effect->setPreferredTintMode(PointerEffectTintMode::Overlay);
                return PointerStyle::styleWithEffect(effect);
            }
            case TileStyle::HoverShadow: {
                auto effect = PointerHoverEffect::effectWithPreview(preview);
                effect->setPrefersShadow(true);
                return PointerStyle::styleWithEffect(effect);
            }
            case TileStyle::HoverUnderlay: {
                auto effect = PointerHoverEffect::effectWithPreview(preview);
                effect->setPreferredTintMode(PointerEffectTintMode::Underlay);
                effect->setPrefersScaledContent(false);
                return PointerStyle::styleWithEffect(effect);
            }
            case TileStyle::RoundedRectShape:
                return PointerStyle::styleWithShape(PointerShape::shapeWithRoundedRect({0, 0, 34, 34}, 10));
            case TileStyle::Hidden:
                return PointerStyle::hiddenPointerStyle();
        }
        return std::nullopt;
    }

    void willEnterRegion(
        PointerInteraction &, const std::shared_ptr<PointerRegion> &, PointerInteractionAnimator &animator
    ) override {
        fadeCaption(animator, caption_, 1);
    }

    void willExitRegion(
        PointerInteraction &, const std::shared_ptr<PointerRegion> &, PointerInteractionAnimator &animator
    ) override {
        fadeCaption(animator, caption_, 0.55);
    }

    private:
    TileStyle style_;
    std::weak_ptr<Label> caption_;
};

// A text-like area whose pointer is a vertical beam as tall as a line.
class BeamDelegate final : public PointerInteractionDelegate {
    public:
    std::optional<PointerStyle>
    styleForRegion(PointerInteraction &, const std::shared_ptr<PointerRegion> &) override {
        return PointerStyle::styleWithShape(
            PointerShape::beamWithPreferredLength(22, Axis::Vertical), Axis::Vertical
        );
    }
};

// A 3 × 3 grid: a region per cell, each highlighted with a rounded rectangle of its cell.
class GridDelegate final : public PointerInteractionDelegate {
    public:
    explicit GridDelegate(std::weak_ptr<Label> readout) : readout_(std::move(readout)) {}

    std::shared_ptr<PointerRegion> regionForRequest(
        PointerInteraction &interaction,
        const PointerRegionRequest &request,
        const std::shared_ptr<PointerRegion> &defaultRegion
    ) override {
        const auto view = interaction.view();
        if (!view) {
            return nullptr;
        }
        const auto size = view->bounds().size;
        if (size.width <= 0 || size.height <= 0) {
            return nullptr;
        }
        const double cellWidth = size.width / 3;
        const double cellHeight = size.height / 3;
        const int column = std::clamp(static_cast<int>(request.location.x / cellWidth), 0, 2);
        const int row = std::clamp(static_cast<int>(request.location.y / cellHeight), 0, 2);
        return PointerRegion::regionWithRect(
            {column * cellWidth, row * cellHeight, cellWidth, cellHeight},
            "cell." + std::to_string(row * 3 + column + 1)
        );
    }

    std::optional<PointerStyle>
    styleForRegion(PointerInteraction &interaction, const std::shared_ptr<PointerRegion> &region) override {
        const auto view = interaction.view();
        if (!view || !region) {
            return std::nullopt;
        }
        // The shape is in the preview's container: the grid's superview.
        const auto cell = region->rect();
        const auto origin = view->convertPointToSuperview({cell.origin.x + 4, cell.origin.y + 4});
        if (!origin) {
            return std::nullopt;
        }
        const ipr::Rect shape{
            origin->x, origin->y, std::max(0.0, cell.size.width - 8), std::max(0.0, cell.size.height - 8)
        };
        return PointerStyle::styleWithEffect(
            PointerHighlightEffect::effectWithPreview(TargetedPreview(view)),
            PointerShape::shapeWithRoundedRect(shape, 10)
        );
    }

    void willEnterRegion(
        PointerInteraction &, const std::shared_ptr<PointerRegion> &region, PointerInteractionAnimator &
    ) override {
        if (const auto readout = readout_.lock()) {
            readout->setText("Over " + region->identifier());
        }
    }

    void willExitRegion(
        PointerInteraction &, const std::shared_ptr<PointerRegion> &, PointerInteractionAnimator &
    ) override {
        if (const auto readout = readout_.lock()) {
            readout->setText("Outside the grid");
        }
    }

    private:
    std::weak_ptr<Label> readout_;
};

// The secondary-click menu of the context menu target.
class MenuDelegate final : public ContextMenuInteractionDelegate {
    public:
    explicit MenuDelegate(std::weak_ptr<Label> readout) : readout_(std::move(readout)) {}

    std::shared_ptr<ContextMenuConfiguration>
    configurationForMenuAtLocation(ContextMenuInteraction &, ipr::Point) override {
        const auto readout = readout_;
        return ContextMenuConfiguration::create("pointer.menu", [readout](const auto &) {
            const auto report = [readout](std::string text) {
                return [readout, text](Action &) {
                    if (const auto label = readout.lock()) {
                        label->setText("Chose " + text);
                    }
                };
            };
            return Menu::create(
                {Action::create("Copy", Image::systemNamed("doc.on.doc"), {}, report("Copy")),
                 Action::create("Pin", Image::systemNamed("pin"), {}, report("Pin")),
                 Action::create("Delete", Image::systemNamed("trash"), {}, report("Delete"))}
            );
        });
    }

    private:
    std::weak_ptr<Label> readout_;
};

std::shared_ptr<Label>
caption(std::string text, double fontSize = 13, bool emphasized = false, size_t lines = 1) {
    return makeGalleryLabel(std::move(text), fontSize, emphasized, lines);
}

std::shared_ptr<View> roundedView(Color color, double radius) {
    auto view = std::make_shared<View>();
    view->setBackgroundColor(color);
    view->layer()->setCornerRadius(radius);
    view->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
    return view;
}

class PointerDemoView final : public ScrollView {
    public:
    static std::shared_ptr<PointerDemoView> create() {
        auto view = std::make_shared<PointerDemoView>();
        view->build(view);
        return view;
    }

    void handlePinch(PinchGestureRecognizer &recognizer) {
        if (recognizer.state() == GestureState::Began) {
            baseScale_ = scale_;
        }
        scale_ = std::clamp(baseScale_ * recognizer.scale(), 0.4, 3.0);
        applyTargetTransform();
    }

    void handleRotation(RotationGestureRecognizer &recognizer) {
        if (recognizer.state() == GestureState::Began) {
            baseRotation_ = rotation_;
        }
        rotation_ = baseRotation_ + recognizer.rotation();
        applyTargetTransform();
    }

    protected:
    void layoutSubviews() override {
        ScrollView::layoutSubviews();
        const auto size = bounds().size;
        const auto safe = safeAreaInsets();
        const double left = margin + safe.left;
        const double width = std::max(0.0, size.width - left - margin - safe.right);
        double y = 16;
        const auto header = [&](const std::shared_ptr<Label> &label) {
            label->setFrame({left, y, width, headerHeight});
            y += headerHeight + 8;
        };

        const auto switchSize = pointerSwitch_->sizeThatFits({width, 44});
        pointerSwitch_->setFrame({left, y, switchSize.width, switchSize.height});
        pointerSwitchLabel_->setFrame(
            {left + switchSize.width + 12,
             y + (switchSize.height - 20) / 2,
             std::max(0.0, width - switchSize.width - 12),
             20}
        );
        y += switchSize.height + 24;

        header(buttonsHeader_);
        y = flow(buttons_, left, y, width, 36);
        y += 24;

        header(tilesHeader_);
        const double tileWidth = tileSize;
        const double captionHeight = 18;
        double x = left;
        for (size_t index = 0; index < tiles_.size(); ++index) {
            if (x + tileWidth > left + width && x > left) {
                x = left;
                y += tileWidth + captionHeight + spacing + 4;
            }
            tiles_[index]->setFrame({x, y, tileWidth, tileWidth});
            tileCaptions_[index]->setFrame({x - 6, y + tileWidth + 4, tileWidth + 12, captionHeight});
            x += tileWidth + spacing;
        }
        y += tileWidth + captionHeight + 4 + 24;

        header(beamHeader_);
        beamText_->setFrame({left, y, width, 66});
        y += 66 + 24;

        header(gridHeader_);
        const double gridSide = std::min(width, 210.0);
        grid_->setFrame({left, y, gridSide, gridSide});
        for (size_t index = 0; index < gridCells_.size(); ++index) {
            const double cell = gridSide / 3;
            gridCells_[index]->setFrame(
                {(index % 3) * cell + 4,
                 (index / 3) * cell + 4,
                 std::max(0.0, cell - 8),
                 std::max(0.0, cell - 8)}
            );
        }
        gridReadout_->setFrame({left + gridSide + 16, y, std::max(0.0, width - gridSide - 16), 20});
        y += gridSide + 24;

        header(segmentedHeader_);
        const auto segmentedSize = segmented_->sizeThatFits({width, std::numeric_limits<double>::infinity()});
        segmented_->setFrame(
            {left, y, std::min(width, std::max(segmentedSize.width, 280.0)), segmentedSize.height}
        );
        y += segmentedSize.height + 24;

        header(barHeader_);
        const auto barSize = bar_->sizeThatFits({width, std::numeric_limits<double>::infinity()});
        bar_->setFrame({left, y, width, barSize.height});
        y += barSize.height + 24;

        header(scrollHeader_);
        inner_->setFrame({left, y, width, 180});
        for (size_t index = 0; index < innerRows_.size(); ++index) {
            innerRows_[index]->setFrame({12, 12 + index * 44.0, std::max(0.0, width - 24), 36});
            innerLabels_[index]->setFrame({12, 8, std::max(0.0, width - 48), 20});
        }
        inner_->setContentSize({width, 12 + innerRows_.size() * 44.0 + 8});
        y += 180 + 24;

        header(transformHeader_);
        transformArea_->setFrame({left, y, width, 200});
        target_->setBounds({0, 0, 110, 110});
        target_->setCenter({width / 2, 100});
        y += 200 + 24;

        header(menuHeader_);
        menuTarget_->setFrame({left, y, std::min(width, 260.0), 64});
        menuLabel_->setFrame({16, 22, std::max(0.0, std::min(width, 260.0) - 32), 20});
        menuReadout_->setFrame({left, y + 72, width, 20});
        y += 64 + 8 + 20 + 24;

        header(lockHeader_);
        const auto lockSize = lockButton_->sizeThatFits({width, 44});
        lockButton_->setFrame({left, y, std::max(lockSize.width, 140.0), std::max(lockSize.height, 36.0)});
        lockReadout_->setFrame({left + std::max(lockSize.width, 140.0) + 16, y + 8, width, 20});
        y += 44 + 32;

        setContentSize({size.width, y});
    }

    void didMoveToWindow() override {
        ScrollView::didMoveToWindow();
        updateLockReadout();
        if (const auto scene = windowScene()) {
            pointerSwitch_->setOn(scene->prefersDrawnPointer());
        }
    }

    private:
    void build(const std::shared_ptr<PointerDemoView> &self) {
        setBackgroundColor(Color::systemBackground());
        setAlwaysBounceVertical(true);

        // Whether UiUi draws its pointer (a UiUi design) in place of the system cursor. Off by default;
        // while off, the host turns mouse presses into touches.
        pointerSwitch_ = std::make_shared<Switch>();
        pointerSwitch_->addAction(
            [weak = std::weak_ptr<PointerDemoView>(self)](std::shared_ptr<Control> control) {
                const auto view = weak.lock();
                const auto toggle = std::dynamic_pointer_cast<Switch>(control);
                if (!view || !toggle) {
                    return;
                }
                if (const auto scene = view->windowScene()) {
                    scene->setPrefersDrawnPointer(toggle->isOn());
                }
            },
            ControlEvent::ValueChanged
        );
        pointerSwitchLabel_ = caption("Show Custom Pointer", 15);
        addSubview(pointerSwitch_);
        addSubview(pointerSwitchLabel_);

        buttonsHeader_ = addHeader("Buttons");
        buildButtons();

        tilesHeader_ = addHeader("Effects and Shapes");
        constexpr std::array<TileStyle, 8> styles = {
            TileStyle::Automatic,
            TileStyle::Highlight,
            TileStyle::Lift,
            TileStyle::HoverOverlay,
            TileStyle::HoverShadow,
            TileStyle::HoverUnderlay,
            TileStyle::RoundedRectShape,
            TileStyle::Hidden,
        };
        for (const auto style : styles) {
            auto tile = roundedView(tileColor(style), style == TileStyle::Lift ? 22 : 16);
            auto label = caption(std::string(tileTitle(style)), 12, true);
            label->setTextAlignment(TextAlignment::Center);
            label->setAlpha(0.55);
            auto delegate = std::make_shared<TileDelegate>(style, label);
            tile->addInteraction(std::make_shared<PointerInteraction>(delegate));
            delegates_.push_back(delegate);
            addSubview(tile);
            addSubview(label);
            tiles_.push_back(tile);
            tileCaptions_.push_back(label);
        }

        beamHeader_ = addHeader("Text Beam");
        beamText_ = caption(
            "Move the pointer over this paragraph: the pointer becomes a vertical beam as tall as a line of "
            "text, as it does over text on iPadOS.",
            15,
            false,
            0
        );
        auto beamDelegate = std::make_shared<BeamDelegate>();
        beamText_->setUserInteractionEnabled(true);
        beamText_->addInteraction(std::make_shared<PointerInteraction>(beamDelegate));
        delegates_.push_back(beamDelegate);
        addSubview(beamText_);

        gridHeader_ = addHeader("Regions");
        grid_ = roundedView(Color::secondarySystemBackground(), 18);
        for (size_t index = 0; index < 9; ++index) {
            auto cell =
                roundedView(Color::systemBlue().withAlphaComponent(0.12f + 0.06f * float(index % 3)), 10);
            cell->setUserInteractionEnabled(false);
            grid_->addSubview(cell);
            gridCells_.push_back(cell);
        }
        gridReadout_ = caption("Outside the grid", 13);
        gridReadout_->setTextColor(Color::secondaryLabel());
        auto gridDelegate = std::make_shared<GridDelegate>(gridReadout_);
        grid_->addInteraction(std::make_shared<PointerInteraction>(gridDelegate));
        delegates_.push_back(gridDelegate);
        addSubview(grid_);
        addSubview(gridReadout_);

        segmentedHeader_ = addHeader("Segmented Control");
        segmented_ = std::make_shared<SegmentedControl>();
        segmented_->setSegments({{"Day"}, {"Week"}, {"Month"}, {"Year"}});
        segmented_->setSelectedSegmentIndex(1);
        addSubview(segmented_);

        barHeader_ = addHeader("Navigation Bar");
        bar_ = std::make_shared<NavigationBar>();
        auto item = std::make_shared<NavigationItem>("Bar Buttons");
        item->setLargeTitleDisplayMode(LargeTitleDisplayMode::Never);
        item->setLeftBarButtonItem(std::make_shared<BarButtonItem>("Edit"));
        auto favorite = std::make_shared<BarButtonItem>();
        favorite->setImage(Image::systemNamed("heart"));
        auto share = std::make_shared<BarButtonItem>();
        share->setImage(Image::systemNamed("square.and.arrow.up"));
        item->setRightBarButtonItems({share, favorite});
        bar_->setItems({item});
        addSubview(bar_);

        scrollHeader_ = addHeader("Wheel and Trackpad Scrolling");
        inner_ = std::make_shared<ScrollView>();
        inner_->setBackgroundColor(Color::secondarySystemBackground());
        inner_->layer()->setCornerRadius(16);
        inner_->layer()->setCornerCurve(ipr::CornerCurve::Continuous);
        inner_->setClipsToBounds(true);
        inner_->setAlwaysBounceVertical(true);
        for (size_t index = 0; index < 16; ++index) {
            auto row = roundedView(Color::systemBackground(), 10);
            auto label = caption("Row " + std::to_string(index + 1), 15);
            row->addSubview(label);
            inner_->addSubview(row);
            innerRows_.push_back(row);
            innerLabels_.push_back(label);
        }
        addSubview(inner_);

        transformHeader_ = addHeader("Pinch and Rotate");
        transformArea_ = roundedView(Color::secondarySystemBackground(), 18);
        target_ = roundedView(Color::systemOrange(), 22);
        auto targetLabel = caption("Pinch or rotate", 12, true);
        targetLabel->setTextAlignment(TextAlignment::Center);
        targetLabel->setFrame({0, 45, 110, 20});
        target_->addSubview(targetLabel);
        transformArea_->addSubview(target_);
        auto pinch = std::make_shared<PinchGestureRecognizer>();
        pinch->addTarget(self, &PointerDemoView::handlePinch);
        pinch->setSimultaneousRecognition([](std::shared_ptr<GestureRecognizer>) { return true; });
        auto rotation = std::make_shared<RotationGestureRecognizer>();
        rotation->addTarget(self, &PointerDemoView::handleRotation);
        rotation->setSimultaneousRecognition([](std::shared_ptr<GestureRecognizer>) { return true; });
        transformArea_->addGestureRecognizer(pinch);
        transformArea_->addGestureRecognizer(rotation);
        addSubview(transformArea_);

        menuHeader_ = addHeader("Secondary Click");
        menuTarget_ = roundedView(Color::systemTeal().withAlphaComponent(0.25f), 16);
        menuLabel_ = caption("Right-click or Control-click", 14, true);
        menuTarget_->addSubview(menuLabel_);
        menuReadout_ = caption("No action chosen yet.", 13);
        menuReadout_->setTextColor(Color::secondaryLabel());
        menuDelegate_ = std::make_shared<MenuDelegate>(menuReadout_);
        menuTarget_->addInteraction(std::make_shared<ContextMenuInteraction>(menuDelegate_));
        addSubview(menuTarget_);
        addSubview(menuReadout_);

        lockHeader_ = addHeader("Pointer Lock");
        lockButton_ = std::make_shared<Button>(ButtonType::System);
        ButtonConfiguration configuration;
        configuration.style = ButtonConfiguration::Style::Gray;
        configuration.title = "Lock Pointer";
        lockButton_->setConfiguration(configuration);
        lockButton_->setPointerInteractionEnabled(true);
        const std::weak_ptr<PointerDemoView> weak = self;
        lockButton_->setAction([weak](auto) {
            if (const auto view = weak.lock()) {
                view->togglePointerLock();
            }
        });
        lockReadout_ = caption("Unlocked", 13);
        lockReadout_->setTextColor(Color::secondaryLabel());
        addSubview(lockButton_);
        addSubview(lockReadout_);
    }

    std::shared_ptr<Label> addHeader(std::string text) {
        auto label = caption(std::move(text), 17, true);
        addSubview(label);
        return label;
    }

    void addButton(const std::shared_ptr<Button> &button) {
        addSubview(button);
        buttons_.push_back(button);
    }

    void buildButtons() {
        const auto titled = [](std::string title) {
            auto button = std::make_shared<Button>(ButtonType::System);
            ButtonConfiguration configuration;
            configuration.style = ButtonConfiguration::Style::Plain;
            configuration.title = std::move(title);
            button->setConfiguration(configuration);
            return button;
        };

        auto automatic = titled("Automatic");
        automatic->setPointerInteractionEnabled(true);
        addButton(automatic);

        auto highlight = titled("Highlight");
        highlight->setPointerStyleProvider(
            [](Button &,
               std::shared_ptr<PointerEffect> effect,
               std::optional<PointerShape> shape) -> std::optional<PointerStyle> {
                return PointerStyle::styleWithEffect(
                    PointerHighlightEffect::effectWithPreview(effect->preview()), shape
                );
            }
        );
        addButton(highlight);

        auto lift = titled("Lift");
        lift->setPointerStyleProvider(
            [](Button &,
               std::shared_ptr<PointerEffect> effect,
               std::optional<PointerShape> shape) -> std::optional<PointerStyle> {
                return PointerStyle::styleWithEffect(
                    PointerLiftEffect::effectWithPreview(effect->preview()), shape
                );
            }
        );
        addButton(lift);

        auto hover = titled("Hover");
        hover->setPointerStyleProvider(
            [](Button &,
               std::shared_ptr<PointerEffect> effect,
               std::optional<PointerShape> shape) -> std::optional<PointerStyle> {
                auto hoverEffect = PointerHoverEffect::effectWithPreview(effect->preview());
                hoverEffect->setPrefersShadow(true);
                return PointerStyle::styleWithEffect(hoverEffect, shape);
            }
        );
        addButton(hover);

        // A close button enables its pointer interaction itself; UiUi draws it as a custom button.
        auto close = std::make_shared<Button>(ButtonType::Close);
        close->setTitle("Close");
        close->setTitleColor(Color::secondaryLabel());
        close->setBackgroundColor(Color::tertiarySystemFill());
        close->layer()->setCornerRadius(18);
        addButton(close);

        // A filled configuration obscures the content: its visual provider proposes a lift.
        auto filled = std::make_shared<Button>(ButtonType::System);
        ButtonConfiguration configuration;
        configuration.style = ButtonConfiguration::Style::Filled;
        configuration.title = "Filled";
        filled->setConfiguration(configuration);
        filled->setPointerInteractionEnabled(true);
        addButton(filled);
    }

    // Lays `views` out in rows at their fitting widths; returns the bottom of the last row.
    double flow(
        const std::vector<std::shared_ptr<Button>> &views,
        double left,
        double top,
        double width,
        double height
    ) {
        double x = left;
        double y = top;
        for (const auto &view : views) {
            const auto fitting = view->sizeThatFits({width, height});
            const double itemWidth = std::min(width, std::max(fitting.width, 72.0));
            if (x + itemWidth > left + width && x > left) {
                x = left;
                y += height + spacing;
            }
            view->setFrame({x, y, itemWidth, height});
            x += itemWidth + spacing;
        }
        return y + height;
    }

    void applyTargetTransform() {
        target_->setTransform(ipr::Transform3D::rotation(rotation_, 0, 0, 1).scaled(scale_, scale_));
    }

    std::shared_ptr<WindowScene> windowScene() const {
        const auto window = this->window();
        return window ? window->windowScene() : nullptr;
    }

    void togglePointerLock() {
        if (const auto scene = windowScene()) {
            scene->setPrefersPointerLocked(!scene->prefersPointerLocked());
        }
        updateLockReadout();
        // The host reports the lock when it takes effect; the readout checks a few times.
        pollsRemaining_ = 8;
        scheduleLockPoll();
    }

    void scheduleLockPoll() {
        const auto dispatcher = EventDispatcher::eventDispatcherForView(*this);
        if (!dispatcher || pollsRemaining_ <= 0) {
            return;
        }
        --pollsRemaining_;
        const std::weak_ptr<PointerDemoView> weak =
            std::static_pointer_cast<PointerDemoView>(shared_from_this());
        dispatcher->addTimer(Timer::create(0.25, false, [weak](Timer &) {
            if (const auto view = weak.lock()) {
                view->updateLockReadout();
                view->scheduleLockPoll();
            }
        }));
    }

    void updateLockReadout() {
        if (!lockReadout_) {
            return;
        }
        const auto scene = windowScene();
        if (!scene) {
            lockReadout_->setText("Not in a window");
            return;
        }
        std::string text = scene->isPointerLocked() ? "Locked" : "Unlocked";
        if (scene->prefersPointerLocked() != scene->isPointerLocked()) {
            text += scene->prefersPointerLocked() ? " (lock requested)" : " (unlock requested)";
        }
        lockReadout_->setText(text);
    }

    std::vector<std::shared_ptr<PointerInteractionDelegate>> delegates_;
    std::shared_ptr<ContextMenuInteractionDelegate> menuDelegate_;
    std::shared_ptr<Switch> pointerSwitch_;
    std::shared_ptr<Label> pointerSwitchLabel_;
    std::shared_ptr<Label> buttonsHeader_;
    std::vector<std::shared_ptr<Button>> buttons_;
    std::shared_ptr<Label> tilesHeader_;
    std::vector<std::shared_ptr<View>> tiles_;
    std::vector<std::shared_ptr<Label>> tileCaptions_;
    std::shared_ptr<Label> beamHeader_;
    std::shared_ptr<Label> beamText_;
    std::shared_ptr<Label> gridHeader_;
    std::shared_ptr<View> grid_;
    std::vector<std::shared_ptr<View>> gridCells_;
    std::shared_ptr<Label> gridReadout_;
    std::shared_ptr<Label> segmentedHeader_;
    std::shared_ptr<SegmentedControl> segmented_;
    std::shared_ptr<Label> barHeader_;
    std::shared_ptr<NavigationBar> bar_;
    std::shared_ptr<Label> scrollHeader_;
    std::shared_ptr<ScrollView> inner_;
    std::vector<std::shared_ptr<View>> innerRows_;
    std::vector<std::shared_ptr<Label>> innerLabels_;
    std::shared_ptr<Label> transformHeader_;
    std::shared_ptr<View> transformArea_;
    std::shared_ptr<View> target_;
    std::shared_ptr<Label> menuHeader_;
    std::shared_ptr<View> menuTarget_;
    std::shared_ptr<Label> menuLabel_;
    std::shared_ptr<Label> menuReadout_;
    std::shared_ptr<Label> lockHeader_;
    std::shared_ptr<Button> lockButton_;
    std::shared_ptr<Label> lockReadout_;
    double scale_ = 1;
    double baseScale_ = 1;
    double rotation_ = 0;
    double baseRotation_ = 0;
    int pollsRemaining_ = 0;
};
} // namespace

std::shared_ptr<View> makePointerDemo() {
    return PointerDemoView::create();
}
