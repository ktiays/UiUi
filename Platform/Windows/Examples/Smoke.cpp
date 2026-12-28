//
//  Smoke.cpp
//  A small UiUi window for Windows: DirectWrite text, Liquid Glass cards, a slider, a switch and a
//  button rendered by IPR's WebGPU backend (Dawn, D3D12).
//

#include "UiUiWin32Host.h"
#include "UiUi/Colors/Color.h"
#include "UiUi/Controllers/ViewController.h"
#include "UiUi/Text/Font/Font.h"
#include "UiUi/Views/Button/Button.h"
#include "UiUi/Views/Label/Label.h"
#include "UiUi/Views/Slider/Slider.h"
#include "UiUi/Views/Switch/Switch.h"
#include "UiUi/Views/View/View.h"
#include "UiUi/Views/VisualEffectView/VisualEffectView.h"
#include "UiUi/VisualEffects/GlassEffect.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

namespace {

using namespace uiui;

Color rgba(float red, float green, float blue, float alpha = 1.0f) {
    return Color(red, green, blue, alpha);
}

std::shared_ptr<Label> makeLabel(std::string text, double size, FontWeight weight, Color color, size_t lines = 1) {
    auto label = std::make_shared<Label>();
    label->setFont(Font::systemFont(size, weight));
    label->setTextColor(color);
    label->setNumberOfLines(lines);
    label->setText(std::move(text));
    return label;
}

class SmokeViewController final : public ViewController {
    public:
    SmokeViewController() {
        setTitle("UiUi en Windows");
    }

    protected:
    void loadView() override {
        root_ = std::make_shared<View>();
        root_->setBackgroundColor(rgba(0.035f, 0.055f, 0.12f));
        root_->setClipsToBounds(true);
        setView(root_);

        blobA_ = std::make_shared<View>();
        blobA_->setBackgroundColor(rgba(0.50f, 0.28f, 0.92f, 0.85f));
        blobA_->layer()->setCornerRadius(190);
        blobA_->setUserInteractionEnabled(false);
        root_->addSubview(blobA_);

        blobB_ = std::make_shared<View>();
        blobB_->setBackgroundColor(rgba(0.12f, 0.62f, 0.80f, 0.75f));
        blobB_->layer()->setCornerRadius(180);
        blobB_->setUserInteractionEnabled(false);
        root_->addSubview(blobB_);

        glass_ = std::make_shared<VisualEffectView>(GlassEffect::effectWithStyle(GlassEffectStyle::Regular));
        glass_->setContinuousCornerRadius(28);
        glass_->setUserInteractionEnabled(false);
        root_->addSubview(glass_);

        title_ = makeLabel("Hola desde UiUi en Windows", 28, FontWeight::Bold, rgba(1, 1, 1));
        root_->addSubview(title_);

        subtitle_ = makeLabel("Liquid Glass · DirectWrite · WebGPU (Dawn / D3D12)", 14, FontWeight::Regular, rgba(1, 1, 1, 0.68f));
        subtitle_->setLineBreakMode(LineBreakMode::TruncatingTail);
        root_->addSubview(subtitle_);

        valueLabel_ = makeLabel("Slider: 50", 15, FontWeight::Medium, rgba(1, 1, 1, 0.92f));
        root_->addSubview(valueLabel_);

        slider_ = std::make_shared<Slider>();
        slider_->setMinimumValue(0);
        slider_->setMaximumValue(100);
        slider_->setValue(50);
        slider_->setContinuous(true);
        slider_->setMinimumTrackTintColor(rgba(0.66f, 0.48f, 0.98f));
        slider_->addAction(
            [this](std::shared_ptr<Control> sender) {
                const auto slider = std::static_pointer_cast<Slider>(sender);
                if (!slider || !valueLabel_) {
                    return;
                }
                valueLabel_->setText("Slider: " + std::to_string(static_cast<int>(std::lround(slider->value()))));
            },
            ControlEvent::ValueChanged
        );
        root_->addSubview(slider_);

        switchLabel_ = makeLabel("Interruptor: activado", 15, FontWeight::Medium, rgba(1, 1, 1, 0.92f));
        root_->addSubview(switchLabel_);

        toggle_ = std::make_shared<Switch>();
        toggle_->setOn(true, false);
        toggle_->setOnTintColor(rgba(0.66f, 0.48f, 0.98f));
        toggle_->addAction(
            [this](std::shared_ptr<Control> sender) {
                const auto toggle = std::static_pointer_cast<Switch>(sender);
                if (!toggle || !switchLabel_) {
                    return;
                }
                switchLabel_->setText(toggle->isOn() ? "Interruptor: activado" : "Interruptor: desactivado");
            },
            ControlEvent::ValueChanged
        );
        root_->addSubview(toggle_);

        button_ = std::make_shared<Button>(ButtonType::System);
        button_->setAction([this](std::shared_ptr<Control>) {
            ++clicks_;
            updateButton();
        });
        root_->addSubview(button_);
        updateButton();

        footer_ = makeLabel("Arrastra el slider, pulsa el interruptor y el botón.", 13, FontWeight::Regular, rgba(1, 1, 1, 0.55f));
        footer_->setTextAlignment(TextAlignment::Center);
        root_->addSubview(footer_);
    }

    void viewWillLayoutSubviews() override {
        ViewController::viewWillLayoutSubviews();
        const ipr::Rect bounds = view()->bounds();
        const double width = bounds.size.width;
        const double height = bounds.size.height;
        blobA_->setFrame({-110, height - 330, 380, 380});
        blobB_->setFrame({width - 230, -110, 360, 360});
        const double margin = 36;
        const double glassTop = 150;
        const double glassHeight = 330;
        glass_->setFrame({margin, glassTop, width - margin * 2, glassHeight});
        title_->setFrame({margin, 52, width - margin * 2, 40});
        subtitle_->setFrame({margin, 96, width - margin * 2, 22});

        const double innerX = margin + 26;
        const double innerWidth = width - (margin + 26) * 2;
        valueLabel_->setFrame({innerX, glassTop + 26, 260, 22});
        slider_->setFrame({innerX - 8, glassTop + 60, innerWidth + 34, 36});
        switchLabel_->setFrame({innerX, glassTop + 128, 300, 22});
        toggle_->setFrame({width - margin - 26 - 58, glassTop + 120, 58, 36});
        button_->setFrame({innerX, glassTop + 200, innerWidth, 46});

        footer_->setFrame({margin, height - 48, width - margin * 2, 20});
    }

    private:
    void updateButton() {
        ButtonConfiguration config;
        config.style = ButtonConfiguration::Style::Tinted;
        config.title = clicks_ == 0 ? "Púlsame"
                                    : "Pulsado " + std::to_string(clicks_) + (clicks_ == 1 ? " vez" : " veces");
        config.fontSize = 15;
        config.titleFont = Font::systemFont(15, FontWeight::Semibold);
        config.cornerRadius = 14;
        button_->setConfiguration(config);
    }

    std::shared_ptr<View> root_;
    std::shared_ptr<View> blobA_;
    std::shared_ptr<View> blobB_;
    std::shared_ptr<VisualEffectView> glass_;
    std::shared_ptr<Label> title_;
    std::shared_ptr<Label> subtitle_;
    std::shared_ptr<Label> valueLabel_;
    std::shared_ptr<Slider> slider_;
    std::shared_ptr<Label> switchLabel_;
    std::shared_ptr<Switch> toggle_;
    std::shared_ptr<Button> button_;
    std::shared_ptr<Label> footer_;
    int clicks_ = 0;
};

} // namespace

int main() {
    uiui::Win32Host::Options options;
    options.title = L"UiUi en Windows · Smoke";
    options.width = 760;
    options.height = 640;
    auto host = uiui::Win32Host::create(options, {}, [] { return std::make_shared<SmokeViewController>(); });
    if (!host) {
        std::fprintf(stderr, "No se pudo crear la ventana de UiUi\n");
        return 1;
    }
    return host->run();
}
