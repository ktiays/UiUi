//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Application/WindowScene.h"
#include "UiUi/Controllers/ViewController.h"
#include "Typeset/TextLayout.h"
#include "UiUi/Views/Button/Button.h"
#include "UiUi/Views/ImageView/ImageView.h"
#include "Scene/ImageContent.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace uiui;

void require(bool condition, const std::string &message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

TraitCollection withStyle(UserInterfaceStyle style) {
    TraitCollection traits;
    traits.userInterfaceStyle = style;
    return traits;
}

const TraitCollection light = withStyle(UserInterfaceStyle::Light);
const TraitCollection dark = withStyle(UserInterfaceStyle::Dark);

// Receives trait changes and records their order in a shared log.
class RecordingView : public View {
    public:
    RecordingView(std::vector<std::string> *log = nullptr, std::string name = {})
        : log_(log), name_(std::move(name)) {}

    std::vector<TraitCollection> previous_;

    protected:
    void traitCollectionDidChange(const TraitCollection &previous) override {
        View::traitCollectionDidChange(previous);
        previous_.push_back(previous);
        if (log_) {
            log_->push_back(name_);
        }
    }

    private:
    std::vector<std::string> *log_;
    std::string name_;
};

// Records tint changes in a shared log.
class TintRecordingView : public View {
    public:
    TintRecordingView(std::vector<std::string> *log, std::string name) : log_(log), name_(std::move(name)) {}

    protected:
    void tintColorDidChange() override {
        View::tintColorDidChange();
        log_->push_back(name_);
    }

    private:
    std::vector<std::string> *log_;
    std::string name_;
};

class RecordingController : public ViewController {
    public:
    RecordingController(std::vector<std::string> *log = nullptr) : log_(log) {}

    std::vector<TraitCollection> previous_;

    protected:
    void traitCollectionDidChange(const TraitCollection &previous) override {
        ViewController::traitCollectionDidChange(previous);
        previous_.push_back(previous);
        if (log_) {
            log_->push_back("controller");
        }
    }

    private:
    std::vector<std::string> *log_;
};

// Opaque white pixels, drawn as a template.
class WhitePixels : public ipr::ImageSource {
    public:
    ipr::Size pixelSize() const override {
        return {2, 2};
    }

    bool rasterize(size_t width, size_t height, ipr::Size, std::vector<uint8_t> &pixels) const override {
        pixels.assign(width * height * 4, 255);
        return true;
    }
};

ipr::Color displayedBackground(const View &view) {
    return view.layer()->backgroundColor();
}

// The first pixel of an image view's content, as premultiplied BGRA.
std::vector<uint8_t> firstPixel(const ImageView &view) {
    const auto content = std::dynamic_pointer_cast<ipr::ImageContent>(view.layer()->content());
    require(content != nullptr, "Image view has no image content");
    std::vector<uint8_t> pixels;
    require(content->source()->rasterize(2, 2, {2, 2}, pixels), "Image content did not rasterize");
    return {pixels.begin(), pixels.begin() + 4};
}

uint8_t level(float component) {
    return static_cast<uint8_t>(std::lround(component * 255));
}

struct Hierarchy {
    std::shared_ptr<WindowScene> scene = std::make_shared<WindowScene>();
    std::shared_ptr<Window> window = std::make_shared<Window>();

    Hierarchy() {
        scene->addWindow(window);
        window->makeKeyAndVisible();
    }
};

void propagation() {
    std::vector<std::string> log;
    Hierarchy hierarchy;
    auto parent = std::make_shared<RecordingView>(&log, "parent");
    auto child = std::make_shared<RecordingView>(&log, "child");
    parent->addSubview(child);
    hierarchy.window->addSubview(parent);
    require(parent->previous_.empty() && child->previous_.empty(), "Unchanged traits must not notify");

    hierarchy.scene->setTraitCollection(dark);
    require(
        hierarchy.window->traitCollection() == dark && parent->traitCollection() == dark &&
            child->traitCollection() == dark,
        "Scene traits did not reach the hierarchy"
    );
    require(log == std::vector<std::string>{"parent", "child"}, "A superview must be notified first");
    require(child->previous_.back() == TraitCollection{}, "The callback must receive the previous traits");
    hierarchy.scene->setTraitCollection(dark);
    require(log.size() == 2, "Setting equal traits notified views");

    child->setOverrideUserInterfaceStyle(UserInterfaceStyle::Light);
    require(
        child->traitCollection() == light && parent->traitCollection() == dark && log.size() == 3,
        "An override must apply to the view alone"
    );
    auto grandchild = std::make_shared<RecordingView>();
    child->addSubview(grandchild);
    require(grandchild->traitCollection() == light, "A new subview must inherit its superview's traits");
    const auto notified = child->previous_.size();
    hierarchy.scene->setTraitCollection(light);
    require(
        child->previous_.size() == notified, "An override must shield its subtree from inherited changes"
    );
    child->setOverrideUserInterfaceStyle(UserInterfaceStyle::Unspecified);
    require(
        child->traitCollection() == light && child->previous_.size() == notified,
        "Clearing an override that matches the inherited traits notified the view"
    );

    // Detached views keep what they last inherited until they are attached again.
    hierarchy.scene->setTraitCollection(dark);
    child->removeFromSuperview();
    hierarchy.scene->setTraitCollection(light);
    require(
        child->traitCollection() == dark && grandchild->traitCollection() == dark, "Detached views changed"
    );
    parent->addSubview(child);
    require(
        child->traitCollection() == light && grandchild->traitCollection() == light,
        "Attaching did not update the subtree"
    );

    hierarchy.window->setOverrideUserInterfaceStyle(UserInterfaceStyle::Dark);
    require(grandchild->traitCollection() == dark, "Window overrides must reach its subviews");
    hierarchy.window->setOverrideUserInterfaceStyle(UserInterfaceStyle::Unspecified);

    auto other = std::make_shared<WindowScene>();
    TraitCollection elevated = dark;
    elevated.userInterfaceLevel = UserInterfaceLevel::Elevated;
    other->setTraitCollection(elevated);
    hierarchy.scene->removeWindow(hierarchy.window);
    other->addWindow(hierarchy.window);
    require(grandchild->traitCollection() == elevated, "A window must take its new scene's traits");

    bool rejected = false;
    try {
        TraitCollection invalid;
        invalid.displayScale = -1;
        other->setTraitCollection(invalid);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    require(rejected && other->traitCollection() == elevated, "A negative display scale must be rejected");
}

void glassTintAmount() {
    Hierarchy hierarchy;
    auto parent = std::make_shared<RecordingView>();
    auto child = std::make_shared<RecordingView>();
    parent->addSubview(child);
    hierarchy.window->addSubview(parent);
    require(!child->traitCollection().glassTintAmount, "The glass tint amount must start unset");

    auto traits = light;
    traits.glassTintAmount = 0;
    hierarchy.scene->setTraitCollection(traits);
    require(child->traitCollection().glassTintAmount == 0.0, "An amount of 0 must reach the hierarchy");

    TraitCollection overrides;
    overrides.glassTintAmount = 1;
    child->setTraitOverrides(overrides);
    require(
        child->traitCollection().glassTintAmount == 1.0 && parent->traitCollection().glassTintAmount == 0.0,
        "An override must apply to the view alone"
    );
    require(
        child->traitCollection().hasDifferentGlassAppearance(traits) &&
            !child->traitCollection().hasDifferentColorAppearance(traits),
        "The amount changes glass, not colors"
    );

    for (const double amount : {-0.1, 1.1, std::nan("")}) {
        bool rejected = false;
        try {
            overrides.glassTintAmount = amount;
            child->setTraitOverrides(overrides);
        } catch (const std::invalid_argument &) {
            rejected = true;
        }
        require(
            rejected && child->traitCollection().glassTintAmount == 1.0,
            "An amount outside 0 to 1 must be rejected"
        );
    }
}

void backgrounds() {
    Hierarchy hierarchy;
    auto view = std::make_shared<View>();
    auto fixed = std::make_shared<View>();
    view->setBackgroundColor(Color::systemBackground());
    fixed->setBackgroundColor(Color::systemRed().resolvedColor(light));
    hierarchy.window->addSubview(view);
    hierarchy.window->addSubview(fixed);
    require(displayedBackground(*view) == ipr::Color{1, 1, 1, 1}, "Background must resolve as light");
    hierarchy.scene->setTraitCollection(dark);
    require(
        displayedBackground(*view) == ipr::Color{0, 0, 0, 1}, "Background did not follow the dark appearance"
    );
    require(view->backgroundColor() == Color::systemBackground(), "The view must keep its dynamic color");
    require(
        displayedBackground(*fixed) == Color::systemRed().components(light), "A fixed background changed"
    );

    // An animation resolves both endpoints with the traits current at each update.
    hierarchy.scene->setTraitCollection(light);
    View::animate(1, 0, {AnimationCurve::Linear}, [&] { view->setBackgroundColor(Color::label()); });
    require(view->backgroundColor() == Color::label(), "The animated color must be the view's color at once");
    view->updateAnimations(10);
    view->updateAnimations(10.5);
    require(std::abs(displayedBackground(*view).red - 0.5f) < 1e-6f, "Light interpolation is incorrect");
    hierarchy.scene->setTraitCollection(dark);
    require(
        std::abs(displayedBackground(*view).red - 0.5f) < 1e-6f,
        "A trait change must not interrupt a running animation"
    );
    view->updateAnimations(10.75);
    require(
        std::abs(displayedBackground(*view).red - 0.75f) < 1e-6f,
        "A running animation did not resolve its endpoints for the dark appearance"
    );
    view->updateAnimations(12);
    require(displayedBackground(*view) == ipr::Color{1, 1, 1, 1}, "Animation did not end on dark label");

    bool thrown = false;
    try {
        View::animate(1, [&] {
            view->setBackgroundColor(Color::systemBlue());
            throw std::runtime_error("abort");
        });
    } catch (const std::runtime_error &) {
        thrown = true;
    }
    require(
        thrown && view->backgroundColor() == Color::label() &&
            displayedBackground(*view) == Color::label().components(dark),
        "A failed animation block must restore the previous color"
    );
}

void controllers() {
    std::vector<std::string> log;
    Hierarchy hierarchy;
    hierarchy.scene->setTraitCollection(light);
    auto controller = std::make_shared<RecordingController>(&log);
    controller->setOverrideUserInterfaceStyle(UserInterfaceStyle::Dark);
    require(controller->traitCollection() == dark, "An unloaded controller must apply its overrides");
    auto view = std::make_shared<RecordingView>(&log, "view");
    controller->setView(view);
    require(view->traitCollection() == dark, "A controller's overrides must reach its view");
    hierarchy.window->addSubview(view);
    require(controller->previous_.empty(), "Attaching with unchanged controller traits notified it");

    auto child = std::make_shared<RecordingController>();
    controller->addChild(child);
    require(child->traitCollection() == dark, "An unloaded child must inherit its parent's traits");
    auto childView = child->view();
    view->addSubview(childView);
    require(childView->traitCollection() == dark, "A child's view must inherit through the view hierarchy");

    log.clear();
    controller->setOverrideUserInterfaceStyle(UserInterfaceStyle::Unspecified);
    require(
        controller->traitCollection() == light && view->traitCollection() == light &&
            child->traitCollection() == light,
        "Clearing the controller override did not restore the inherited traits"
    );
    require(
        log == std::vector<std::string>{"controller", "view"}, "A controller must be notified before its view"
    );
    require(controller->previous_.back() == dark, "The controller callback lost the previous traits");

    view->setOverrideUserInterfaceStyle(UserInterfaceStyle::Dark);
    require(
        view->traitCollection() == dark && controller->traitCollection() == light,
        "A view's own override must not change its controller's traits"
    );
}

void images() {
    Hierarchy hierarchy;
    const auto image = Image::fromSource(std::make_shared<WhitePixels>());
    const auto templated = image->withRenderingMode(ImageRenderingMode::AlwaysTemplate);
    auto tinted = std::make_shared<ImageView>(templated);
    // An ImageView that fits its image into its bounds draws nothing while they are empty.
    tinted->setFrame({0, 0, 2, 2});
    tinted->setTintColor(Color::label());
    hierarchy.window->addSubview(tinted);
    require(firstPixel(*tinted)[2] == 0, "Template image did not draw in the light label color");
    hierarchy.scene->setTraitCollection(dark);
    require(firstPixel(*tinted)[2] == 255, "Template image did not follow the dark label color");

    // A template image draws in the tint the view inherits, updating when the tint changes.
    auto container = std::make_shared<View>();
    container->setTintColor(Color{1, 0, 0, 1});
    auto inherited = std::make_shared<ImageView>(templated);
    inherited->setFrame({0, 0, 2, 2});
    container->addSubview(inherited);
    hierarchy.window->addSubview(container);
    require(
        firstPixel(*inherited)[2] == 255 && firstPixel(*inherited)[0] == 0,
        "Template image did not draw in the inherited tint"
    );
    container->setTintColor(Color{0, 0, 1, 1});
    require(
        firstPixel(*inherited)[0] == 255 && firstPixel(*inherited)[2] == 0,
        "Template image did not follow the inherited tint"
    );

    const auto red = image->withTintColor(Color::systemRed());
    require(image->withTraitCollection(dark) == image, "An image without a dynamic tint must return itself");
    const auto resolved = red->withTraitCollection(dark);
    require(resolved != red, "A dynamic tint must resolve to another image");
    std::vector<uint8_t> pixels;
    require(resolved->source()->rasterize(2, 2, {2, 2}, pixels), "Resolved tint did not rasterize");
    const auto expected = Color::systemRed().components(dark);
    require(
        pixels[2] == level(expected.red) && pixels[1] == level(expected.green) &&
            pixels[0] == level(expected.blue),
        "Resolved tint is not the dark system red"
    );
    auto view = std::make_shared<ImageView>(red);
    view->setFrame({0, 0, 2, 2});
    hierarchy.window->addSubview(view);
    require(firstPixel(*view)[1] == level(expected.green), "Image view did not resolve an image's tint");
    hierarchy.scene->setTraitCollection(light);
    require(
        firstPixel(*view)[1] == level(Color::systemRed().components(light).green),
        "Image view did not resolve the tint again"
    );
}

// View::tintColor: inheritance, the default, and the views setTintColor and reparenting notify.
void tints() {
    using Log = std::vector<std::string>;
    Log log;
    const auto make = [&](const char *name) { return std::make_shared<TintRecordingView>(&log, name); };
    auto root = make("root");
    auto child = make("child");
    auto grandchild = make("grandchild");
    auto tinted = make("tinted");
    auto tintedChild = make("tintedChild");
    root->addSubview(child);
    child->addSubview(grandchild);
    root->addSubview(tinted);
    tinted->addSubview(tintedChild);
    require(log.empty(), "Adding subviews with the same inherited tint notified them");
    require(grandchild->tintColor() == Color::systemBlue(), "The default tint must be systemBlue");

    tinted->setTintColor(Color::systemRed());
    require(log == Log{"tinted", "tintedChild"}, "Setting a tint did not notify the view and its subtree");
    require(tintedChild->tintColor() == Color::systemRed(), "A subview did not inherit its superview's tint");
    log.clear();
    root->setTintColor(Color::systemGreen());
    require(log == Log{"root", "child", "grandchild"}, "A view that defines its own tint must end the visit");
    require(grandchild->tintColor() == Color::systemGreen(), "The tint was not inherited through the chain");
    require(tintedChild->tintColor() == Color::systemRed(), "An ancestor's tint replaced a defined one");
    log.clear();
    root->setTintColor(Color::systemGreen());
    require(log.empty(), "An unchanged tint notified views");

    tinted->setTintColor(Color::tintColor());
    require(!tinted->definesTintColor(), "Color::tintColor must be stored as an inherited tint");
    require(log == Log{"tinted", "tintedChild"}, "Clearing a tint did not notify the subtree");
    require(tintedChild->tintColor() == Color::systemGreen(), "A cleared tint did not inherit again");
    log.clear();

    auto plain = std::make_shared<View>();
    plain->addSubview(child);
    require(log == Log{"child", "grandchild"}, "Moving to a superview with another tint did not notify");
    require(grandchild->tintColor() == Color::systemBlue(), "A moved subtree kept its old tint");
    log.clear();
    std::make_shared<View>()->addSubview(child);
    require(log.empty(), "Moving between superviews with the same tint notified views");
    root->addSubview(child);
    log.clear();
    child->removeFromSuperview();
    require(log == Log{"child", "grandchild"}, "Removing a view from a tinted superview did not notify");
    log.clear();
    tinted->setTintColor(Color::systemRed());
    log.clear();
    plain->addSubview(tinted);
    require(log.empty(), "A view that defines its tint was notified when moved");
}

void buttons() {
    Hierarchy hierarchy;
    hierarchy.scene->setTraitCollection(light);
    auto button = std::make_shared<Button>();
    ButtonConfiguration configuration;
    configuration.style = ButtonConfiguration::Style::Filled;
    configuration.title = "Filled";
    button->setConfiguration(configuration);
    button->setFrame({0, 0, 160, 44});
    hierarchy.window->addSubview(button);
    hierarchy.window->layoutIfNeeded();
    const auto background = button->subviews().front();
    require(
        background->backgroundColor().components() == Color::systemBlue().components(light),
        "Filled background must be the light tint"
    );
    hierarchy.scene->setTraitCollection(dark);
    hierarchy.window->layoutIfNeeded();
    require(
        background->backgroundColor().components() == Color::systemBlue().components(dark),
        "Filled background did not follow the dark tint"
    );
    require(!button->hasPendingAnimations(), "An appearance change must not animate the configuration");
    auto system = std::make_shared<Button>(ButtonType::System);
    system->setTitle("System");
    require(system->currentTitleColor() == Color::systemBlue(), "System title must use the dynamic tint");
    system->setEnabled(false);
    require(
        system->currentTitleColor().components(dark) == ipr::Color{0.550f, 0.550f, 0.550f, 0.35f},
        "Disabled System title color did not match expected dark gray"
    );
    if (typeset::TextLayout::isSupported()) {
        auto gray = std::make_shared<Button>();
        configuration.style = ButtonConfiguration::Style::Gray;
        gray->setConfiguration(configuration);
        gray->setFrame({0, 0, 160, 44});
        hierarchy.window->addSubview(gray);
        hierarchy.window->layoutIfNeeded();
        const auto grayTitle = gray->titleLabel();
        const auto darkContent = grayTitle->layer()->content();
        hierarchy.scene->setTraitCollection(light);
        hierarchy.window->layoutIfNeeded();
        require(
            grayTitle->layer()->content() && grayTitle->layer()->content() != darkContent,
            "Gray title did not render again"
        );
    }
}
} // namespace

int main() {
    try {
        propagation();
        glassTintAmount();
        backgrounds();
        controllers();
        images();
        tints();
        buttons();
        std::cout << "UiUi trait propagation tests passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
