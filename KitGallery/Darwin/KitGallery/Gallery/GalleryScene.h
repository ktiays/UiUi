//
//  Created by ktiays on 2026/9/22.
//  Copyright (c) 2026 ktiays. All rights reserved.
//
#pragma once
#include "UiUi/Views/Control/Control.h"
#include "UiUi/Views/Label/Label.h"
#include "UiUi/Views/ScrollView/ScrollView.h"
#include <array>
#include <memory>
#include <string_view>

namespace uiui {
class SegmentedControl;
class Slider;
} // namespace uiui

class VisualEffectShowcaseView final : public uiui::View {
    public:
    VisualEffectShowcaseView();

    ~VisualEffectShowcaseView() override;

    static std::shared_ptr<VisualEffectShowcaseView> create();

    const std::shared_ptr<uiui::ScrollView> &scrollView() const;

    const std::shared_ptr<uiui::Slider> &cornerRadiusSlider() const;

    const std::shared_ptr<uiui::Slider> &spacingSlider() const;

    const std::shared_ptr<uiui::Slider> &tintAmountSlider() const;

    const std::shared_ptr<uiui::SegmentedControl> &wallpaperPicker() const;

    double blockCornerRadius() const;

    void applyBlockCornerRadius(double radius);

    void applyGlassSpacing(double spacing);

    // Overrides the system's glass tint amount, clear (0) to tinted (1), in the showcase.
    void applyGlassTintAmount(double amount);

    protected:
    void traitCollectionDidChange(const uiui::TraitCollection &previous) override;

    void layoutSubviews() override;

    void safeAreaInsetsDidChange() override;

    private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class GalleryScene : public uiui::View {
    public:
    static std::shared_ptr<GalleryScene> create();

    size_t selectedIndex() const;

    std::shared_ptr<uiui::View> preview() const;

    void selectComponent(size_t index);

    protected:
    void layoutSubviews() override;

    private:
    void configure();

    size_t selectedIndex_ = 0;
    std::shared_ptr<uiui::View> sidebar_;
    std::shared_ptr<uiui::ScrollView> sidebarScroll_;
    std::shared_ptr<uiui::Label> heading_;
    std::shared_ptr<uiui::Label> title_;
    std::shared_ptr<uiui::Label> detail_;
    std::shared_ptr<uiui::Control> reset_;
    std::array<std::shared_ptr<uiui::Control>, 23> items_;
    std::shared_ptr<uiui::View> preview_;
};

size_t galleryComponentCount();

std::string_view galleryComponentName(size_t index);

std::string_view galleryComponentDescription(size_t index);

std::shared_ptr<uiui::View> makeGalleryPreview(size_t index);
