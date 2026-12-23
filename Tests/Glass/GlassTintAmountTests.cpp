#include "Scene/GlassBackgroundFilter.h"
#include "Source/Glass/GlassLayers/GlassLayers.h"
#include "Source/Views/NavigationBar/Internal/PlatterContainerView.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Controllers/AlertController/AlertController.h"
#include "UiUi/Controllers/Presentation/SheetPresentationController.h"
#include "UiUi/Views/TabBar/TabBar.h"
#include "UiUi/Views/VisualEffectView/VisualEffectView.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace uiui;
using detail::glass::GlassMaterialProvider;
using detail::glass::GlassVariant;
using detail::glass::ResolvedGlass;

void require(bool condition, const std::string &message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

bool near(double a, double b) {
    return std::abs(a - b) < 1e-6;
}

ResolvedGlass
resolve(GlassVariant variant, double side, UserInterfaceStyle style, std::optional<double> amount) {
    return GlassMaterialProvider::resolve({variant, {200, side}, style, std::nullopt, 3, amount});
}

// What the slider changes in iOS 27.3's regular glass, at three heights and five amounts.
void regular() {
    struct Row {
        double amount;
        double normalOpacity;
        double blendOpacity;
        double lightFillOpacity;
        double darkFillOpacity;
        double darkFillWhite;
        // At 44, 88 and 160 points.
        double darkMaxLuminance[3];
        // The backdrop capture's scale on a 3x display, which falls as less detail shows through.
        double backdropScale[3];
    };

    constexpr Row rows[] = {
        {0, 0, 0.675, 0, 0, 0.125, {0.6, 0.51, 0.45}, {0.5, 0.5, 1.0 / 3}},
        {0.25, 0.25, 0.7875, 0.1, 0, 0.0625, {0.6, 0.48, 0.4}, {0.5, 0.5, 1.0 / 3}},
        {0.5, 0.5, 0.9, 0.2, 0, 0, {0.6, 0.45, 0.35}, {0.5, 0.5, 0.25}},
        {0.75, 0.75, 0.9, 0.35, 0.25, 0.0625, {0.6, 0.45, 0.35}, {0.5, 0.5, 0.25}},
        {1, 1, 0.9, 0.5, 0.5, 0.125, {0.6, 0.45, 0.35}, {0.125, 0.125, 0.125}},
    };
    constexpr double sides[] = {44, 88, 160};
    for (const auto &row : rows) {
        for (size_t index = 0; index < 3; ++index) {
            const auto where =
                " at " + std::to_string(row.amount) + ", " + std::to_string(sides[index]) + " pt";
            const auto light =
                resolve(GlassVariant::Regular, sides[index], UserInterfaceStyle::Light, row.amount);
            const auto dark =
                resolve(GlassVariant::Regular, sides[index], UserInterfaceStyle::Dark, row.amount);
            require(
                near(light.blurFillNormalOpacity, row.normalOpacity) &&
                    near(light.blurFillLightenOpacity, row.blendOpacity) && light.blurFillDarkenOpacity == 0,
                "Light blur fill is incorrect" + where
            );
            require(
                near(dark.blurFillNormalOpacity, row.normalOpacity) &&
                    near(dark.blurFillDarkenOpacity, row.blendOpacity) && dark.blurFillLightenOpacity == 0,
                "Dark blur fill is incorrect" + where
            );
            require(
                near(light.faceFillOpacity, row.lightFillOpacity) && light.faceFillWhite == 1 &&
                    near(light.faceMaxLuminance, 0.94),
                "Light face is incorrect" + where
            );
            require(
                near(dark.faceFillOpacity, row.darkFillOpacity) &&
                    near(dark.faceFillWhite, row.darkFillWhite) &&
                    near(dark.faceMaxLuminance, row.darkMaxLuminance[index]),
                "Dark face is incorrect" + where
            );
            for (const auto &[glass, style] :
                 {std::pair(light, UserInterfaceStyle::Light), std::pair(dark, UserInterfaceStyle::Dark)}) {
                require(
                    near(detail::glass::backdropScale(glass, 1.0 / 3), row.backdropScale[index]),
                    "Backdrop scale is incorrect" + where
                );
                const auto standard = resolve(GlassVariant::Regular, sides[index], style, std::nullopt);
                require(
                    glass.shadowOpacity == standard.shadowOpacity &&
                        glass.shadowRadius == standard.shadowRadius &&
                        glass.ringShadowOpacity == standard.ringShadowOpacity,
                    "Shadows must not follow the amount" + where
                );
            }
        }
    }
}

// Clear glass sharpens towards 0 and gains a blur fill above the middle, which widens its capture.
void clear() {
    struct Row {
        double amount;
        double blurRadius;
        double fillRadius;
        double fillOpacity;
        bool wideCapture;
    };

    constexpr Row rows[] = {
        {0, 0, 0, 0, false},
        {0.25, 0.375, 0, 0, false},
        {0.5, 0.75, 0, 0, false},
        {0.75, 0.75, 8, 0.5, true},
        {1, 0.75, 8, 1, true},
    };
    for (const auto &row : rows) {
        const auto glass = resolve(GlassVariant::Clear, 44, UserInterfaceStyle::Light, row.amount);
        const auto where = " at " + std::to_string(row.amount);
        require(near(glass.blurRadius, row.blurRadius), "Clear blur is incorrect" + where);
        require(
            near(glass.blurFillRadius, row.fillRadius) && near(glass.blurFillNormalOpacity, row.fillOpacity),
            "Clear blur fill is incorrect" + where
        );
        const double margin = detail::glass::sdfBackdropMargin(glass);
        require(near(margin, row.wideCapture ? 16 : 1.6 / 3), "Clear capture margin is incorrect" + where);
        require(detail::glass::backdropScale(glass, 1.0 / 3) == 0.5, "Clear backdrop scale is fixed" + where);
    }
}

void variants() {
    for (const auto style : {UserInterfaceStyle::Light, UserInterfaceStyle::Dark}) {
        for (const auto variant :
             {GlassVariant::Regular, GlassVariant::Clear, GlassVariant::Slider, GlassVariant::Control}) {
            const auto unset = resolve(variant, 80, style, std::nullopt);
            require(unset == resolve(variant, 80, style, 0.5), "An unset amount must resolve as 0.5");
            const bool lens = variant == GlassVariant::Slider || variant == GlassVariant::Control;
            require(lens == (unset == resolve(variant, 80, style, 1)), "Only lenses ignore the amount");
        }
    }
}

// The face fill animates as drawn, its gray times its opacity: a transparent end adds no gray of its own.
void interpolation() {
    const auto light = resolve(GlassVariant::Regular, 80, UserInterfaceStyle::Light, 1);
    const auto transparent = resolve(GlassVariant::Regular, 80, UserInterfaceStyle::Dark, 0.5);
    const auto dark = resolve(GlassVariant::Regular, 80, UserInterfaceStyle::Dark, 1);
    const auto drawn = [](const ResolvedGlass &glass) { return glass.faceFillWhite * glass.faceFillOpacity; };
    for (const auto &[from, to] :
         {std::pair(light, transparent), std::pair(transparent, dark), std::pair(light, dark)}) {
        for (const double progress : {0.0, 0.25, 0.5, 1.0}) {
            const auto glass = ResolvedGlass::interpolated(from, to, progress);
            require(
                near(drawn(glass), drawn(from) + (drawn(to) - drawn(from)) * progress),
                "The face fill did not interpolate as drawn"
            );
        }
    }
    require(
        near(ResolvedGlass::interpolated(light, transparent, 0.5).faceFillWhite, 1),
        "A fading white fill must stay white"
    );
}

// The blur fill opacity of every glass drawn in a layer tree, which for regular glass is the amount. Lenses,
// which ignore the amount, have no blur fill.
void collectAmounts(const ipr::Layer &layer, std::vector<double> &amounts) {
    for (const auto &filter : layer.filters()) {
        const auto *glass = dynamic_cast<const ipr::GlassBackgroundFilter *>(filter.get());
        if (glass && glass->inputs().blurFillBlurRadius > 0) {
            amounts.push_back(glass->inputs().blurFillNormalOpacity);
        }
    }
    for (const auto &sublayer : layer.sublayers()) {
        collectAmounts(*sublayer, amounts);
    }
}

void requireAmount(const View &view, double amount, const std::string &name) {
    std::vector<double> amounts;
    collectAmounts(*view.outermostLayer(), amounts);
    require(!amounts.empty(), name + " draws no glass");
    for (const double drawn : amounts) {
        require(
            near(drawn, amount), name + " drew " + std::to_string(drawn) + " at " + std::to_string(amount)
        );
    }
}

// Glass on screen follows the scene's amount without a layout or an effect change.
void views() {
    auto scene = std::make_shared<WindowScene>();
    auto window = std::make_shared<Window>();
    scene->setBounds({0, 0, 400, 800});
    window->setFrame({0, 0, 400, 800});
    scene->addWindow(window);
    window->makeKeyAndVisible();

    const auto makeGlass = [](ipr::Rect frame) {
        auto view =
            std::make_shared<VisualEffectView>(GlassEffect::effectWithStyle(GlassEffectStyle::Regular));
        view->setFrame(frame);
        return view;
    };
    const auto single = makeGlass({20, 20, 200, 60});
    window->addSubview(single);

    const auto container = std::make_shared<VisualEffectView>(GlassContainerEffect::effectWithSpacing(20));
    container->setFrame({20, 100, 300, 60});
    container->contentView()->addSubview(makeGlass({0, 0, 100, 60}));
    container->contentView()->addSubview(makeGlass({110, 0, 100, 60}));
    window->addSubview(container);

    const auto platters = std::make_shared<detail::navigationBar::PlatterContainerView>();
    platters->setFrame({0, 200, 400, 60});
    platters->setPlatterShapes({{{20, 0, 100, 44}, 22}}, {100, 44}, {});
    window->addSubview(platters);

    const auto tabBar = std::make_shared<TabBar>();
    tabBar->setItems({{"first", "First"}, {"second", "Second"}});
    tabBar->setFrame({0, 700, 400, 83});
    window->addSubview(tabBar);
    window->layoutIfNeeded();

    const auto check = [&](double amount) {
        requireAmount(*single, amount, "A glass effect");
        requireAmount(*container, amount, "A glass container");
        requireAmount(*platters, amount, "A navigation bar platter");
        requireAmount(*tabBar, amount, "A tab bar");
    };
    check(0.5);
    for (const double amount : {0.0, 0.3, 1.0}) {
        TraitCollection traits;
        traits.glassTintAmount = amount;
        scene->setTraitCollection(traits);
        check(amount);
    }

    // A view's own amount reaches its glass alone.
    TraitCollection overrides;
    overrides.glassTintAmount = 0.2;
    single->setTraitOverrides(overrides);
    requireAmount(*single, 0.2, "An overridden glass effect");
    requireAmount(*container, 1, "A glass container");
}

// An alert and a sheet that are already up take a new amount.
void presentations() {
    for (const bool sheet : {false, true}) {
        auto scene = std::make_shared<WindowScene>();
        auto window = std::make_shared<Window>();
        auto root = std::make_shared<ViewController>();
        scene->setBounds({0, 0, 400, 800});
        window->setFrame({0, 0, 400, 800});
        scene->addWindow(window);
        window->setRootViewController(root);
        window->makeKeyAndVisible();
        window->layoutIfNeeded();

        std::shared_ptr<ViewController> presented;
        if (sheet) {
            presented = std::make_shared<ViewController>();
            presented->setModalPresentationStyle(PresentationStyle::PageSheet);
            presented->sheetPresentationController()->setDetents(
                {SheetPresentationController::Detent::medium()}
            );
        } else {
            const auto alert = AlertController::create("Title", "Message");
            alert->addAction(AlertAction::create("OK", AlertAction::Style::Default));
            presented = alert;
        }
        root->present(presented, false);
        window->layoutIfNeeded();
        const std::string name = sheet ? "A sheet" : "An alert";
        requireAmount(*window, 0.5, name);
        for (const double amount : {0.0, 0.3, 1.0}) {
            TraitCollection traits;
            traits.glassTintAmount = amount;
            scene->setTraitCollection(traits);
            window->layoutIfNeeded();
            requireAmount(*window, amount, name);
        }
    }
}
} // namespace

int main() {
    try {
        regular();
        clear();
        variants();
        interpolation();
        views();
        presentations();
        std::cout << "UiUi glass tint amount tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
