#include "Scene/GlassBackgroundFilter.h"
#include "Source/Application/Internal/GlobalState.h"
#include "Source/Glass/GlassLayers/GlassLayers.h"
#include "Source/Menus/ContextMenu/Internal/ContextMenuView.h"
#include "Source/Views/NavigationBar/Internal/PlatterContainerView.h"
#include "UiUi/Application/WindowScene.h"
#include "UiUi/Controllers/AlertController/AlertController.h"
#include "UiUi/Controllers/Presentation/SheetPresentationController.h"
#include "UiUi/Menus/Action/Action.h"
#include "UiUi/Menus/Menu/Menu.h"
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
using detail::GlobalState;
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

// Without an amount of its own, glass takes the system's, which is 0.5 where there is no setting.
void variants() {
    for (const auto style : {UserInterfaceStyle::Light, UserInterfaceStyle::Dark}) {
        for (const auto variant :
             {GlassVariant::Regular, GlassVariant::Clear, GlassVariant::Slider, GlassVariant::Control}) {
            const auto standard = resolve(variant, 80, style, std::nullopt);
            require(standard == resolve(variant, 80, style, 0.5), "The default amount must be 0.5");
            const bool lens = variant == GlassVariant::Slider || variant == GlassVariant::Control;
            require(lens == (standard == resolve(variant, 80, style, 1)), "Only lenses ignore the amount");

            GlobalState::shared().setGlassTintAmount(0.8);
            require(
                resolve(variant, 80, style, std::nullopt) == resolve(variant, 80, style, 0.8),
                "Glass without an amount must take the system's"
            );
            require(resolve(variant, 80, style, 0.5) == standard, "An explicit amount must win");
            GlobalState::shared().setGlassTintAmount(0.5);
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

// The inputs of every glass drawn in a layer tree. Lenses, which ignore the amount, have no blur fill.
void collectGlass(const ipr::Layer &layer, std::vector<ipr::GlassBackgroundInputs> &glasses) {
    for (const auto &filter : layer.filters()) {
        const auto *glass = dynamic_cast<const ipr::GlassBackgroundFilter *>(filter.get());
        if (glass && glass->inputs().blurFillBlurRadius > 0) {
            glasses.push_back(glass->inputs());
        }
    }
    for (const auto &sublayer : layer.sublayers()) {
        collectGlass(*sublayer, glasses);
    }
}

std::vector<ipr::GlassBackgroundInputs> glassIn(const View &view) {
    std::vector<ipr::GlassBackgroundInputs> glasses;
    collectGlass(*view.outermostLayer(), glasses);
    return glasses;
}

// The view draws `count` regular glasses, whose blur fill opacity is the amount.
void requireAmount(const View &view, double amount, const std::string &name, size_t count = 1) {
    const auto glasses = glassIn(view);
    require(
        glasses.size() == count,
        name + " draws " + std::to_string(glasses.size()) + " glasses, not " + std::to_string(count)
    );
    for (const auto &glass : glasses) {
        const double drawn = glass.blurFillNormalOpacity;
        require(
            near(drawn, amount), name + " drew " + std::to_string(drawn) + " at " + std::to_string(amount)
        );
    }
}

// A window on a scene, at the default amount before and after.
struct Screen {
    std::shared_ptr<WindowScene> scene = std::make_shared<WindowScene>();
    std::shared_ptr<Window> window = std::make_shared<Window>();

    explicit Screen(const std::shared_ptr<ViewController> &root = nullptr) {
        GlobalState::shared().setGlassTintAmount(0.5);
        scene->setBounds({0, 0, 400, 800});
        window->setFrame({0, 0, 400, 800});
        scene->addWindow(window);
        if (root) {
            window->setRootViewController(root);
        }
        window->makeKeyAndVisible();
        window->layoutIfNeeded();
    }

    ~Screen() {
        GlobalState::shared().setGlassTintAmount(0.5);
    }
};

std::shared_ptr<VisualEffectView> makeGlass(ipr::Rect frame) {
    auto view = std::make_shared<VisualEffectView>(GlassEffect::effectWithStyle(GlassEffectStyle::Regular));
    view->setFrame(frame);
    return view;
}

std::shared_ptr<VisualEffectView> makeContainer(ipr::Rect frame) {
    auto view = std::make_shared<VisualEffectView>(GlassContainerEffect::effectWithSpacing(20));
    view->setFrame(frame);
    return view;
}

// Glass on screen follows the system's amount without a layout or a trait change.
void views() {
    Screen screen;
    const auto &window = screen.window;
    const auto single = makeGlass({20, 20, 200, 60});
    window->addSubview(single);

    // Two containers; the elements of each share one glass.
    const auto first = makeContainer({20, 100, 300, 60});
    first->contentView()->addSubview(makeGlass({0, 0, 100, 60}));
    first->contentView()->addSubview(makeGlass({110, 0, 100, 60}));
    window->addSubview(first);
    const auto second = makeContainer({20, 180, 300, 60});
    second->contentView()->addSubview(makeGlass({0, 0, 100, 60}));
    window->addSubview(second);

    // A platter that fades in a navigation transition has a glass of its own.
    const auto platters = std::make_shared<detail::navigationBar::PlatterContainerView>();
    platters->setFrame({0, 260, 400, 60});
    platters->setPlatterShapes(
        {{{20, 0, 100, 44}, 22}}, {100, 44}, {{{{200, 0, 60, 44}, 22}, 0.5, {60, 44}}}
    );
    window->addSubview(platters);

    const auto tabBar = std::make_shared<TabBar>();
    tabBar->setItems({{"first", "First"}, {"second", "Second"}});
    tabBar->setFrame({0, 700, 400, 83});
    window->addSubview(tabBar);
    window->layoutIfNeeded();

    // A press scales the tab bar's platter; a layout pass would set its frame under the scale.
    std::shared_ptr<View> platter;
    for (const auto &view : tabBar->subviews()) {
        if (view->layer()->name() == "TabBarItemPlatterView") {
            platter = view;
        }
    }
    require(platter != nullptr, "The tab bar has no platter");
    platter->setTransform(ipr::Transform3D::scale(1.1, 1.1, 1));
    const auto center = platter->center();
    const auto bounds = platter->bounds();

    const auto check = [&](double amount) {
        requireAmount(*single, amount, "A glass effect");
        requireAmount(*first, amount, "The first glass container");
        requireAmount(*second, amount, "The second glass container");
        requireAmount(*platters, amount, "A navigation bar's platters", 2);
        requireAmount(*tabBar, amount, "A tab bar");
    };
    check(0.5);
    const auto traits = single->traitCollection();
    for (const double amount : {0.0, 0.3, 1.0}) {
        GlobalState::shared().setGlassTintAmount(amount);
        check(amount);
    }
    require(single->traitCollection() == traits, "The amount must not change the traits");
    require(
        platter->center() == center && platter->bounds() == bounds &&
            platter->transform() == ipr::Transform3D::scale(1.1, 1.1, 1),
        "The amount must not lay the tab bar's platter out"
    );

    // Views that are gone, and glass that a view no longer shows, no longer observe.
    std::weak_ptr<VisualEffectView> gone;
    {
        const auto temporary = makeGlass({20, 340, 100, 60});
        window->addSubview(temporary);
        requireAmount(*temporary, 1, "A new glass effect");
        temporary->removeFromSuperview();
        gone = temporary;
    }
    require(gone.expired(), "An observer must not keep its view alive");
    first->removeFromSuperview();
    single->setEffect(nullptr);
    GlobalState::shared().setGlassTintAmount(0.6);
    requireAmount(*single, 0.6, "A view without an effect", 0);
    requireAmount(*second, 0.6, "The remaining container");
    single->setEffect(GlassEffect::effectWithStyle(GlassEffectStyle::Regular));
    requireAmount(*single, 0.6, "A restored glass effect");
    GlobalState::shared().setGlassTintAmount(0.7);
    requireAmount(*single, 0.7, "A restored glass effect");
}

// A glass effect moves between a glass of its own and its container's.
void grouping() {
    Screen screen;
    const auto container = makeContainer({20, 20, 300, 60});
    container->contentView()->addSubview(makeGlass({0, 0, 100, 60}));
    screen.window->addSubview(container);
    const auto moving = makeGlass({110, 0, 100, 60});
    screen.window->addSubview(moving);
    screen.window->layoutIfNeeded();

    double amount = 0.1;
    for (int round = 0; round < 2; ++round) {
        GlobalState::shared().setGlassTintAmount(amount += 0.1);
        requireAmount(*moving, amount, "A standalone glass effect");
        requireAmount(*container, amount, "A container beside it");

        moving->removeFromSuperview();
        container->contentView()->addSubview(moving);
        screen.window->layoutIfNeeded();
        GlobalState::shared().setGlassTintAmount(amount += 0.1);
        requireAmount(*moving, amount, "A grouped glass effect", 0);
        requireAmount(*container, amount, "Its container");

        moving->removeFromSuperview();
        // The amount changes while the view is in no window.
        GlobalState::shared().setGlassTintAmount(amount += 0.1);
        screen.window->addSubview(moving);
        screen.window->layoutIfNeeded();
        requireAmount(*moving, amount, "An ungrouped glass effect");
        requireAmount(*container, amount, "The container it left");
    }
}

// An amount of a view's own applies to its glass alone and hides the system's changes.
void overrides() {
    Screen screen;
    const auto single = makeGlass({20, 20, 200, 60});
    const auto other = makeGlass({20, 100, 200, 60});
    const auto container = makeContainer({20, 180, 300, 60});
    const auto grouped = makeGlass({0, 0, 100, 60});
    container->contentView()->addSubview(grouped);
    for (const auto &view : {single, other, container}) {
        screen.window->addSubview(view);
    }
    screen.window->layoutIfNeeded();

    single->setGlassTintAmountOverride(0.2);
    container->setGlassTintAmountOverride(0.3);
    const auto check = [&](double amount) {
        requireAmount(*single, 0.2, "An overridden glass effect");
        requireAmount(*container, 0.3, "An overridden container");
        requireAmount(*other, amount, "Another glass effect");
        require(GlobalState::shared().glassTintAmount() == amount, "An override must not change the setting");
    };
    check(0.5);
    GlobalState::shared().setGlassTintAmount(0.9);
    check(0.9);
    single->setFrame({20, 20, 200, 80});
    grouped->setFrame({0, 0, 120, 60});
    screen.window->layoutIfNeeded();
    check(0.9);

    single->setGlassTintAmountOverride(std::nullopt);
    container->setGlassTintAmountOverride(std::nullopt);
    requireAmount(*single, 0.9, "A glass effect without its override");
    requireAmount(*container, 0.9, "A container without its override");
    GlobalState::shared().setGlassTintAmount(0.4);
    requireAmount(*single, 0.4, "A glass effect without its override");
    requireAmount(*container, 0.4, "A container without its override");

    for (const double amount : {-0.1, 1.1, std::nan("")}) {
        bool rejected = false;
        try {
            single->setGlassTintAmountOverride(amount);
        } catch (const std::invalid_argument &) {
            rejected = true;
        }
        require(rejected && !single->glassTintAmountOverride(), "An amount outside 0 to 1 must be rejected");
    }
}

// Glass that fades in when the amount changes goes on from where it is, to the new amount.
void transitions() {
    Screen screen;
    const auto view = std::make_shared<VisualEffectView>();
    view->setFrame({20, 20, 200, 60});
    screen.window->addSubview(view);
    screen.window->layoutIfNeeded();
    View::animate(1, [&] { view->setEffect(GlassEffect::effectWithStyle(GlassEffectStyle::Regular)); });
    const auto drawnAt = [&](double timestamp) {
        view->updateAnimations(timestamp);
        const auto glasses = glassIn(*view);
        return glasses.empty() ? 0.0 : static_cast<double>(glasses.front().blurFillNormalOpacity);
    };
    drawnAt(10);
    require(near(drawnAt(10.5), 0.25), "The glass must be half way in");
    GlobalState::shared().setGlassTintAmount(1);
    require(near(drawnAt(10.5), 0.5), "The amount must not end or restart the transition");
    const double later = drawnAt(10.75);
    require(later > 0.5 && later < 1, "The transition must go on");
    require(near(drawnAt(11), 1), "The transition must end at the new amount");
    GlobalState::shared().setGlassTintAmount(0.2);
    require(near(drawnAt(12), 0.2), "Glass must follow after its transition");
}

// An alert and a sheet that are already up take a new amount.
void presentations() {
    for (const bool sheet : {false, true}) {
        const auto root = std::make_shared<ViewController>();
        Screen screen(root);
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
        screen.window->layoutIfNeeded();
        const std::string name = sheet ? "A sheet" : "An alert";
        requireAmount(*screen.window, 0.5, name);
        const auto bounds = presented->view()->bounds();
        for (const double amount : {0.0, 0.3, 1.0}) {
            GlobalState::shared().setGlassTintAmount(amount);
            if (!sheet) {
                // An alert resolves its glass in the next layout, which needs no new size.
                screen.window->layoutIfNeeded();
            }
            requireAmount(*screen.window, amount, name);
            if (sheet) {
                const auto glass = glassIn(*screen.window).front();
                require(
                    glass.outerRefractionAmount == 0 && glass.bleedOpacity.value_or(0) == 0,
                    "A sheet's glass must stay without outer refraction and bleed"
                );
            }
        }
        require(presented->view()->bounds() == bounds, name + " must keep its size");
    }
}

// A sheet's glass turns dark with the interface, at the amount it has.
void sheetAppearance() {
    const auto root = std::make_shared<ViewController>();
    Screen screen(root);
    const auto presented = std::make_shared<ViewController>();
    presented->setModalPresentationStyle(PresentationStyle::PageSheet);
    presented->sheetPresentationController()->setDetents({SheetPresentationController::Detent::medium()});
    root->present(presented, false);
    screen.window->layoutIfNeeded();
    GlobalState::shared().setGlassTintAmount(0.8);
    for (const auto style : {UserInterfaceStyle::Dark, UserInterfaceStyle::Light}) {
        TraitCollection traits;
        traits.userInterfaceStyle = style;
        screen.scene->setTraitCollection(traits);
        requireAmount(*screen.window, 0.8, "A sheet");
        const auto glass = glassIn(*screen.window).front();
        require(
            (glass.blurFillDarkenOpacity > 0) == (style == UserInterfaceStyle::Dark) &&
                (glass.blurFillLightenOpacity > 0) == (style == UserInterfaceStyle::Light),
            "A sheet's glass must follow the interface style"
        );
    }
}

// An open menu, its submenu, and the morph it opens with take a new amount.
void menus() {
    Screen screen;
    const auto button = std::make_shared<View>();
    button->setFrame({340, 60, 44, 44});
    screen.window->addSubview(button);
    screen.window->layoutIfNeeded();

    const auto item = [](const char *title) { return Action::create(title, Action::Handler()); };
    const auto submenu = Menu::create("More", {item("Three"), item("Four")});
    const auto menu = Menu::create({item("One"), item("Two"), submenu});
    for (const bool animated : {true, false}) {
        GlobalState::shared().setGlassTintAmount(0.5);
        detail::contextMenu::ContextMenuSource source;
        source.groupRect = source.presentedGroupRect = source.itemRect = {340, 60, 44, 44};
        source.groupContent = button;
        source.itemContent = button;
        const auto view = std::make_shared<detail::contextMenu::ContextMenuView>(menu, source);
        screen.window->addSubview(view);
        view->present(animated);
        double time = 10;
        const auto advance = [&](double duration) {
            for (const double end = time + duration; time < end; time += 1.0 / 60) {
                screen.window->layoutIfNeeded();
                screen.window->updateAnimations(time);
            }
        };
        if (animated) {
            // The menu's own glass is ready behind the morph's.
            advance(0.1);
            const double progress = view->presentationProgress();
            const auto shapes = view->morphGlassView()->shapes();
            require(progress > 0 && progress < 1, "The menu must be opening");
            GlobalState::shared().setGlassTintAmount(0.2);
            requireAmount(*view->morphGlassView(), 0.2, "An opening menu");
            require(
                view->presentationProgress() == progress && view->morphGlassView()->shapes() == shapes,
                "The amount must not move the morph"
            );
            advance(0.05);
            require(view->presentationProgress() > progress, "The menu must go on opening");
            requireAmount(*view->morphGlassView(), 0.2, "An opening menu");
        }
        advance(3);
        require(view->isPresented(), "The menu must be open");
        const auto frame = view->menuFrame();
        for (const double amount : {0.0, 0.3, 1.0}) {
            GlobalState::shared().setGlassTintAmount(amount);
            requireAmount(*view->glassView(), amount, "An open menu");
        }
        view->selectElement(submenu);
        advance(3);
        require(view->submenuDepth() == 1, "The submenu must be open");
        for (const double amount : {0.0, 0.3, 1.0}) {
            GlobalState::shared().setGlassTintAmount(amount);
            requireAmount(*view->menuView(), amount, "A menu and its submenu", 2);
        }
        require(view->menuFrame() == frame, "The amount must not move the menu");

        view->dismiss(detail::contextMenu::DismissalReason::Programmatic, true);
        advance(0.1);
        GlobalState::shared().setGlassTintAmount(0.4);
        require(view->isDismissing(), "The amount must not end a dismissal");
        advance(5);
        require(!view->superview(), "The menu must close");
        GlobalState::shared().setGlassTintAmount(0.6);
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
        grouping();
        overrides();
        transitions();
        presentations();
        sheetAppearance();
        menus();
        std::cout << "UiUi glass tint amount tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
